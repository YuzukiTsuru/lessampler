"""Renders: a queue that turns songs into WAV files with the lessampler binary."""
from __future__ import annotations

import array
import csv
import importlib.util
import json
import os
import queue
import shutil
import signal
import subprocess
import sys
import threading
import time
import wave
from pathlib import Path

from song import ust_bytes
from lessampler_host.plan import PlanNote, format_plan

TEST = Path(__file__).resolve().parents[1]
F0_PIECE_S = 20
F0_CONTEXT_S = 1
FADE_S = 0.005
MODELS = {"nhv": ("nhv", "NHVSing"), "pc-nsf-hifigan": ("nsf", "PC-NSF-HiFiGAN")}
ENGINE_CONFIG = '[audio_model]\nbackend = "world"\n[neural]\npreset = "{preset}"\nmodel_path = {model}\n'


class Cancelled(Exception):
    pass


class Failed(Exception):
    pass


def find_models(folders: list[Path]) -> dict[str, Path]:
    found = {}
    for folder in folders:
        for path in sorted(folder.rglob("*.onnx")):
            for name, (mark, _) in MODELS.items():
                if mark in path.name.lower():
                    found.setdefault(name, path.resolve())
    return found


def cut_wave(source: Path, target: Path, start_s: float, end_s: float) -> float:
    """Copy a part of a 16-bit WAV with short fades. Returns the start that was used."""
    with wave.open(str(source), "rb") as reader:
        rate = reader.getframerate()
        first = min(max(0, int(start_s * rate)), reader.getnframes())
        reader.setpos(first)
        samples = array.array("h", reader.readframes(max(0, int(end_s * rate) - first)))
        parameters = reader.getparams()
    if len(samples) < rate // 10:
        raise Failed("the selection holds no sound")
    fade = int(FADE_S * rate)
    for i in range(fade):
        samples[i] = samples[i] * i // fade
        samples[-1 - i] = samples[-1 - i] * i // fade
    with wave.open(str(target), "wb") as writer:
        writer.setparams(parameters)
        writer.writeframes(samples.tobytes())
    return first / rate


def wave_length(path: Path) -> tuple[float, int]:
    """Seconds and sample rate."""
    with wave.open(str(path), "rb") as reader:
        return reader.getnframes() / reader.getframerate(), reader.getframerate()


class Renders:
    def __init__(self, work: Path, lessampler: Path, models: dict[str, Path]) -> None:
        self.folder = work / "renders"
        self.cache = work / "notes"
        self.engines = work / "engines"
        self.folder.mkdir(parents=True, exist_ok=True)
        self.lessampler = lessampler
        self.models = models
        self.lock = threading.Lock()
        self.jobs: dict[str, dict[str, object]] = {}
        self.waiting: queue.Queue[str] = queue.Queue()
        self.stopped: set[str] = set()
        self.process: tuple[str, subprocess.Popen[str]] | None = None
        for path in self.folder.glob("*/job.json"):
            job = json.loads(path.read_text(encoding="utf-8"))
            if job["state"] in ("queued", "running"):
                job.update(state="failed", error="the server stopped during this render")
            self.jobs[job["id"]] = job
        threading.Thread(target=self.work, daemon=True).start()

    # Requests

    def engine_list(self) -> list[dict[str, str]]:
        return [{"id": "world", "label": "WORLD"}] + [{"id": name, "label": MODELS[name][1]} for name in self.models]

    def add(self, song: dict[str, object], name: str, bank: Path, bank_name: str, options: dict[str, object]) -> dict[str, object]:
        with self.lock:
            stamp = time.strftime("%Y%m%d-%H%M%S")
            number = 1
            while f"{stamp}-{number}" in self.jobs:
                number += 1
            job = {
                "id": f"{stamp}-{number}", "name": name, "bank": str(bank), "bank_name": bank_name, **options,
                "created": time.time(), "state": "queued", "stage": "", "done": 0, "total": 0, "error": "",
                "warnings": [], "versions": [], "faults": None, "marks": [],
            }
            folder = self.folder / job["id"]
            folder.mkdir()
            (folder / "song.ust").write_bytes(ust_bytes(song, name))
            (folder / "song.json").write_text(json.dumps(song, ensure_ascii=False), encoding="utf-8")
            self.jobs[job["id"]] = job
            self.save(job)
        self.waiting.put(job["id"])
        return job

    def list(self) -> list[dict[str, object]]:
        with self.lock:
            return json.loads(json.dumps(sorted(self.jobs.values(), key=lambda job: job["created"], reverse=True)))

    def cancel(self, name: str) -> None:
        with self.lock:
            job = self.jobs[name]
            if job["state"] == "queued":
                job["state"] = "cancelled"
                self.save(job)
            elif job["state"] == "running":
                self.stopped.add(name)
                if self.process is not None and self.process[0] == name:
                    os.killpg(self.process[1].pid, signal.SIGTERM)

    def delete(self, name: str) -> None:
        with self.lock:
            if self.jobs[name]["state"] in ("queued", "running"):
                raise ValueError("stop the render first")
            del self.jobs[name]
            shutil.rmtree(self.folder / name)

    def set_marks(self, name: str, marks: list[dict[str, object]]) -> None:
        self.change(name, marks=marks)

    def file(self, name: str, wanted: str) -> Path | None:
        """A finished file of a render; both names come from the browser."""
        with self.lock:
            job = self.jobs.get(name)
            versions = {version["id"] for version in job["versions"]} if job else set()
        stem, _, kind = wanted.rpartition(".")
        if job and (wanted == "song.json" or (stem in versions and kind in ("wav", "f0"))):
            path = self.folder / name / wanted
            return path if path.is_file() else None
        return None

    # The worker: one render at a time, the binary already uses every CPU.

    def save(self, job: dict[str, object]) -> None:
        path = self.folder / job["id"] / "job.json"
        temporary = path.with_suffix(".tmp")
        temporary.write_text(json.dumps(job, ensure_ascii=False, indent=1), encoding="utf-8")
        temporary.replace(path)

    def change(self, name: str, **values: object) -> None:
        with self.lock:
            self.jobs[name].update(values)
            self.save(self.jobs[name])

    def work(self) -> None:
        while True:
            name = self.waiting.get()
            if name not in self.jobs or self.jobs[name]["state"] != "queued":
                continue
            self.change(name, state="running")
            try:
                self.render(name)
                self.change(name, state="done", stage="")
            except Cancelled:
                self.change(name, state="cancelled", stage="")
            except Exception as error:  # noqa: BLE001 - the queue must go on
                self.change(name, state="failed", stage="", error=str(error) or type(error).__name__)
            finally:
                self.stopped.discard(name)

    def run(self, name: str, command: list[str], codes: tuple[int, ...] = (0,)) -> str:
        """Run a command that cancel() can stop. Returns its standard output."""
        with self.lock:
            if name in self.stopped:
                raise Cancelled
            log = open(self.folder / name / "log.txt", "a+", encoding="utf-8", errors="replace")
            log.seek(0, os.SEEK_END)
            before = log.tell()
            process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=log, text=True, errors="replace",
                                       start_new_session=True)
            self.process = (name, process)
        lines = []
        with log:
            for line in process.stdout:
                if line.startswith("progress "):
                    with self.lock:
                        self.jobs[name]["done"], self.jobs[name]["total"] = map(int, line.split()[1:])
                else:
                    lines.append(line)
            code = process.wait()
            with self.lock:
                self.process = None
                if name in self.stopped:
                    raise Cancelled
            log.flush()
            log.seek(before)
            errors = log.read()
        warnings = [line.removeprefix("[warn] ") for line in errors.splitlines() if line.startswith("[warn]")]
        if warnings:
            self.change(name, warnings=self.jobs[name]["warnings"] + warnings[:200])
        if code not in codes:
            output = [line for line in ("".join(lines) + errors).splitlines() if line.strip()]
            raise Failed(output[-1][:500] if output else f"{Path(command[0]).name} stopped with code {code}")
        return "".join(lines)

    def engine(self, name: str) -> Path:
        """A copy of the binary beside its own settings; it follows a new build."""
        if not self.lessampler.is_file():
            raise Failed(f"lessampler is not built: {self.lessampler}")
        folder = self.engines / name
        folder.mkdir(parents=True, exist_ok=True)
        binary = folder / "lessampler"
        now = self.lessampler.stat()
        if not binary.is_file() or (binary.stat().st_mtime_ns, binary.stat().st_size) != (now.st_mtime_ns, now.st_size):
            temporary = folder / "lessampler.new"
            shutil.copy2(self.lessampler, temporary)
            temporary.replace(binary)
        model = str(self.models[name]) if name in self.models else ""
        text = ENGINE_CONFIG.format(preset=name if model else "nhv", model=json.dumps(model, ensure_ascii=False))
        config = folder / "lessampler.less"
        if not config.is_file() or config.read_text(encoding="utf-8") != text:
            config.write_text(text, encoding="utf-8")
        return binary

    def render(self, name: str) -> None:
        job = self.jobs[name]
        folder = self.folder / name
        world = str(self.engine("world"))
        self.change(name, stage="notes")
        command = [sys.executable, "-B", str(TEST / "utau-cli/render_ust.py"), "--ust", str(folder / "song.ust"),
                   "--voicebank", job["bank"], "--output", str(folder / "full.wav"), "--lessampler", world,
                   "--master", "none", "--join", job["join"], "--dynamics", str(job["dynamics"]),
                   "--cache", str(self.cache), "--progress"]
        for option in ("vibrato", "portamento"):
            command.append(f"--auto-{option}" if job[option] else f"--no-auto-{option}")
        self.run(name, command)

        mix, start = folder / "full.wav", 0.0
        if job["range"]:
            mix = folder / "part.wav"
            start = cut_wave(folder / "full.wav", mix, *job["range"])
        seconds, rate = wave_length(mix)

        versions: list[dict[str, object]] = []
        labels = {engine["id"]: engine["label"] for engine in self.engine_list()}
        for engine in job["engines"]:
            self.change(name, stage=engine, done=0, total=0)
            output = folder / f"{engine}.wav"
            version = {"id": engine, "label": labels[engine], "start_s": start, "seconds": seconds, "error": "",
                       "f0": False, "lost": None}
            try:
                if engine == "world":
                    plan = folder / "master.toml"
                    note = PlanNote(mix.resolve(), 0.0, seconds * 1000.0, 0.0, "0,0,0,100,100,100,100")
                    plan.write_text(format_plan([note], output.resolve(), rate, job["master"]), encoding="utf-8")
                    self.run(name, [world, "--plan", str(plan)])
                else:
                    self.run(name, [str(self.engine(engine)), "--polish", str(mix), str(output), job["master"]])
            except Failed as error:
                version["error"] = str(error)
            versions.append(version)
            self.change(name, versions=[dict(version) for version in versions])
        if all(version["error"] for version in versions):
            raise Failed(versions[0]["error"])

        for version in versions:
            if not version["error"]:
                self.change(name, stage="pitch")
                self.pitch(name, folder / f"{version['id']}.wav", start)
                version["f0"] = True
                self.change(name, versions=[dict(version) for version in versions])
        if importlib.util.find_spec("numpy") is None:
            self.change(name, warnings=self.jobs[name]["warnings"] + ["numpy is missing, so nothing was checked"])
            return
        self.change(name, stage="check")
        song = ["--ust", str(folder / "song.ust"), "--voicebank", job["bank"]]
        for version in versions:
            if version["id"] != "world" and not version["error"]:
                version["lost"] = self.report(name, "check_polish.py", [
                    *song, "--offset", str(start), str(mix), str(folder / f"{version['id']}.wav"),
                ])
                self.change(name, versions=[dict(version) for version in versions])
        report = self.report(name, "check_artifacts.py", [*song, str(folder / "full.wav")])
        if report is not None:
            faults = next(iter(report.values()))["faults"]
            if job["range"]:
                faults = [fault for fault in faults if fault["end_s"] > start and fault["start_s"] < start + seconds]
            self.change(name, faults=faults)

    def report(self, name: str, script: str, arguments: list[str]):
        """Run a check. The audio is good even when a check breaks, so that is only a warning."""
        path = self.folder / name / "report.json"
        path.unlink(missing_ok=True)
        try:
            self.run(name, [sys.executable, "-B", str(TEST / "quality" / script), "--json", str(path), *arguments], (0, 1))
            return json.loads(path.read_text(encoding="utf-8"))
        except (Failed, OSError, ValueError):
            self.change(name, warnings=self.jobs[name]["warnings"] + [f"{script} failed, see log.txt of this render"])
            return None

    def pitch(self, name: str, source: Path, song_start: float) -> None:
        """Write the sung pitch as [[song seconds, Hz], ...]. Pieces keep the estimator's memory small."""
        seconds, _ = wave_length(source)
        track = []
        piece, table = source.with_name("piece.wav"), source.with_name("piece.csv")
        start = 0.0
        while start < seconds - 0.1:
            first = max(0.0, start - F0_CONTEXT_S)
            end = start + F0_PIECE_S if seconds - start > 1.5 * F0_PIECE_S else seconds
            used = cut_wave(source, piece, first, min(seconds, end + F0_CONTEXT_S))
            self.run(name, [str(self.engines / "world/lessampler"), "--f0", str(piece), str(table)])
            with table.open(newline="") as stream:
                for row in csv.DictReader(stream):
                    moment = used + float(row["time_ms"]) / 1000.0
                    if start <= moment < end:
                        track.append([round(song_start + moment, 4), round(float(row["f0_hz"]), 1)])
            start = end
        piece.unlink(missing_ok=True)
        table.unlink(missing_ok=True)
        source.with_suffix(".f0").write_text(json.dumps(track, separators=(",", ":")), encoding="utf-8")
