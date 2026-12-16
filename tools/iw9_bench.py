import argparse
import collections
import datetime
import os
import pathlib
import re
import subprocess
import sys

TOOLS = pathlib.Path(__file__).resolve().parent
ROOT = TOOLS.parent
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(TOOLS / "re"))

import zone_diff
from fphdr import read_headers
from idx import asset_indices
from mdmp import minidump

ASSET_LOOP_RETURNS = {0x6BC4479, 0x6BC42AB, 0x28EC30D}  # 1.25 asset switch 0x6BC4270, asset loop 0x28EC2A0
BELOW_NORMAL = 0x00004000


def check_exe(exe):
	built = ROOT / "build" / "bin" / "x64" / "Release" / "zonetool.exe"
	if not exe.is_file():
		sys.exit(f"exe not found: {exe}")
	run_stat = exe.stat()
	print(f"exe   {exe}  {run_stat.st_size} bytes  {datetime.datetime.fromtimestamp(run_stat.st_mtime):%Y-%m-%d %H:%M:%S}")
	if not built.is_file():
		print(f"build {built} not found")
		return False
	built_stat = built.stat()
	print(f"build {built}  {built_stat.st_size} bytes  {datetime.datetime.fromtimestamp(built_stat.st_mtime):%Y-%m-%d %H:%M:%S}")
	same = exe.resolve() == built.resolve() or (run_stat.st_size == built_stat.st_size and int(run_stat.st_mtime) >= int(built_stat.st_mtime))
	print("exe matches the build output" if same else "WARNING: exe differs from the build output (old copy?)")
	return same


def run_zonetool(exe, work_dir, args, log):
	command = [str(exe), "-game", "iw9", *args]
	print(">", " ".join(f'"{a}"' if " " in a else a for a in command))
	flags = BELOW_NORMAL if os.name == "nt" else 0
	with open(log, "wb") as output:
		result = subprocess.run(command, cwd=work_dir, stdout=output, stderr=subprocess.STDOUT, creationflags=flags)
	return result.returncode, zone_diff.read_text(log)


def stats(exe, work_dir, game_dir, zone, threads, log):
	code, text = run_zonetool(exe, work_dir, ["-threads", str(threads), "-path", str(game_dir), "verifyzone", str(zone), "-stats"], log)
	try:
		return zone_diff.parse_stats(text)
	except ValueError:
		tail = "\n".join(text.splitlines()[-8:])
		sys.exit(f"verifyzone {zone} gave no stats (exit {code}):\n{tail}")


def print_patch_header(game_dir, zone):
	patch = pathlib.Path(game_dir) / f"{zone}.fp"
	if not patch.is_file():
		return
	headers = read_headers(patch)
	if len(headers) == 2:
		target = headers[1]
		blocks = " ".join(f"{i}:0x{b:X}" for i, b in enumerate(target["blocks"]) if b)
		print(f"stock .fp target header: size 0x{target['size']:X} walk 0x{target['walk']:X} blocks {blocks}")


def bench(args):
	work_dir = pathlib.Path(args.work_dir)
	work_dir.mkdir(parents=True, exist_ok=True)
	check_exe(pathlib.Path(args.exe))
	built_zone = args.built or f"{args.zone}_zt"
	built_path = pathlib.Path(built_zone)
	if not built_path.suffix and args.built_dir:
		built_path = pathlib.Path(args.built_dir) / f"{built_zone}.ff"

	print_patch_header(args.game_dir, args.zone)
	stock = stats(args.exe, work_dir, args.game_dir, args.zone, args.threads, work_dir / f"stats_{args.zone}.log")
	built = stats(args.exe, work_dir, args.game_dir, built_path, args.threads, work_dir / f"stats_{built_path.stem}.log")
	rows, types = zone_diff.compare(stock, built, args.tolerance)
	print()
	print(zone_diff.format_report(stock, built, rows, types, args.all))
	flagged = any(r[5] for r in rows) or any(t[3] for t in types)
	print("\nresult:", "FLAGGED" if flagged else "PASS")
	return 1 if flagged else 0


def csv_rows(csv_path):
	rows = []
	for line in pathlib.Path(csv_path).read_text(encoding="utf-8", errors="replace").splitlines():
		parts = line.split(",")
		if len(parts) >= 2 and parts[0] not in ("rename", "addpath", "require", "ignore", "") and not line.startswith("//"):
			rows.append(line)
	return rows


def triage(args):
	folder = pathlib.Path(args.triage)
	dumps = sorted(folder.glob("*/crash.dmp"), key=lambda p: p.stat().st_mtime)
	if not dumps:
		sys.exit(f"no */crash.dmp in {folder}")
	newest = dumps[-1]
	print(f"crash {newest.parent.name}")

	info = newest.parent / "info.txt"
	if info.is_file():
		text = info.read_text(errors="replace")
		for key in ("Exception Code", "Exception RVA", "Extended Info"):
			match = re.search(rf"^{key}:\s*(.*)$", text, re.MULTILINE)
			if match:
				print(f"  {key.lower()}: {match.group(1).strip()}")
		stack = re.findall(r"0x([0-9A-Fa-f]+)\s*\[cod\.exe\]|\+0x([0-9A-Fa-f]+)", text.split("callstack:", 1)[-1].split("registers:", 1)[0])
		rvas = [a or b for a, b in stack]
		if rvas:
			print("  callstack:", " ".join(rvas))

	dump = minidump(newest)
	base = dump.module_base("cod.exe")
	print(f"  module base 0x{base:X}")
	indices = asset_indices(dump, "cod.exe", ASSET_LOOP_RETURNS, args.max_index or 1 << 20)
	indices = [i for i in indices if i >= args.min_index]
	print("  asset index candidates:", " ".join(map(str, indices)) or "none")
	if args.csv and indices:
		rows = csv_rows(args.csv)
		for index in indices:
			if index < len(rows):
				print(f"  {index}: {rows[index]}")
	return 0


def verify_all(args):
	work_dir = pathlib.Path(args.work_dir)
	work_dir.mkdir(parents=True, exist_ok=True)
	check_exe(pathlib.Path(args.exe))
	_, text = run_zonetool(args.exe, work_dir, ["-threads", str(args.threads), "-path", str(args.game_dir), "verifyzone", "--all"], work_dir / "verify_all.log")
	reasons = collections.Counter()
	examples = {}
	for line in text.splitlines():
		match = re.match(r"^(\S+?\.ff|[^:\s]+): (.+)$", line.strip())
		if not match or "zones passed" in line:
			continue
		reason = re.sub(r"0x[0-9A-Fa-f]+|\b\d+\b", "N", match.group(2))
		reason = re.sub(r"\"[^\"]*\"", "\"*\"", reason)
		reasons[reason] += 1
		examples.setdefault(reason, pathlib.Path(match.group(1)).stem)
	summary = re.search(r"(\d+) of (\d+) zones passed", text)
	print(summary.group(0) if summary else "no summary line (see verify_all.log)")
	for reason, count in reasons.most_common():
		print(f"{count:6}  {reason[:140]}  (e.g. {examples[reason]})")
	return 0 if summary and summary.group(1) == summary.group(2) else 1


def main():
	parser = argparse.ArgumentParser(description="IW9 zone bench: stock against built stats, crash triage and verifyzone --all.")
	parser.add_argument("--exe", default=str(ROOT / "build" / "bin" / "x64" / "Release" / "zonetool.exe"), help="zonetool.exe to run")
	parser.add_argument("--game-dir", help="IW9 game folder (stock zones and oo2core)")
	parser.add_argument("--work-dir", help="scratch folder for logs and the zonetool working directory")
	parser.add_argument("--zone", default="mp_fort", help="stock zone name")
	parser.add_argument("--built", help="built zone name or .ff path (default <zone>_zt)")
	parser.add_argument("--built-dir", help="folder of the built zone, for example <IW9>/usermaps/mp_fort_zt")
	parser.add_argument("--threads", type=int, default=6)
	parser.add_argument("--tolerance", type=float, default=5.0)
	parser.add_argument("--all", action="store_true", help="print rows without a flag too")
	parser.add_argument("--triage", metavar="MINIDUMPS_DIR", help="read the newest crash dump in this folder")
	parser.add_argument("--csv", help="zone_source CSV that maps an asset index to a row (for --triage)")
	parser.add_argument("--max-index", type=lambda v: int(v, 0), default=0, help="asset count of the zone (for --triage)")
	parser.add_argument("--min-index", type=lambda v: int(v, 0), default=16, help="hide index candidates below this value (for --triage)")
	parser.add_argument("--verify-all", action="store_true", help="run verifyzone --all and group the failures by reason")
	args = parser.parse_args()
	sys.stdout.reconfigure(encoding="utf-8")

	if args.triage:
		sys.exit(triage(args))
	if not args.game_dir or not args.work_dir:
		parser.error("--game-dir and --work-dir are required")
	sys.exit(verify_all(args) if args.verify_all else bench(args))


if __name__ == "__main__":
	main()
