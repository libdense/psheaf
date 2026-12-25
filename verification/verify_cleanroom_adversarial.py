#!/usr/bin/env python3
"""Clean-room adversarial verifier for psheaf (python3 -B -O safe: 0 assert gates, 0 hardcoded paths)."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def run_cmd(cmd, *, stdin_data=None, cwd=ROOT):
    p = subprocess.run(cmd, input=stdin_data, capture_output=True, text=True, cwd=str(cwd))
    return p.returncode, p.stdout, p.stderr


def fail(msg):
    print(f"[FAIL] {msg}", file=sys.stderr)
    sys.exit(1)


def main():
    results = {}

    # 1. Core LOC budget (< 1100 LOC)
    core_loc = len((ROOT / "src" / "psheaf_core.c").read_text().splitlines())
    if core_loc > 1100:
        fail(f"core LOC {core_loc} > 1100")
    results["core_loc"] = core_loc

    # 2. Multi-compiler & WASM 5-way bit-exact parity
    with tempfile.TemporaryDirectory(prefix="psheaf_cr_") as td:
        td_p = Path(td)
        b_o0 = td_p / "psheaf_o0"
        b_cl = td_p / "psheaf_clang"
        b_as = td_p / "psheaf_asan"
        b_gt = td_p / "psheaf_glean_true"
        inc_flags = [f"-I{ROOT / 'include'}", f"-I{ROOT / 'build'}"]
        builds = [
            (["gcc", "-O0", "-std=c11", "-Wall", "-Wextra", "-Werror", "-ffp-contract=off",
              *inc_flags, "-DPSHEAF_NATIVE_MAIN", str(ROOT / "src/psheaf_core.c"), "-o", str(b_o0)], "gcc_o0"),
            (["clang", "-O3", "-std=c11", "-Wall", "-Wextra", "-Werror", "-ffp-contract=off",
              *inc_flags, "-DPSHEAF_NATIVE_MAIN", str(ROOT / "src/psheaf_core.c"), "-o", str(b_cl)], "clang_o3"),
            (["clang", "-O3", "-std=c11", "-Wall", "-Wextra", "-Werror", "-ffp-contract=off",
              "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
              *inc_flags, "-DPSHEAF_NATIVE_MAIN", str(ROOT / "src/psheaf_core.c"), "-o", str(b_as)], "asan_ubsan"),
            (["gcc", "-O3", "-std=c11", "-Wall", "-Wextra", "-Werror", "-ffp-contract=off",
              *inc_flags, "-DGLEAN_TRUE", "-DPSHEAF_NATIVE_MAIN", str(ROOT / "src/psheaf_core.c"), "-o", str(b_gt)], "glean_true"),
        ]
        for cmd, tag in builds:
            rc, _, err = run_cmd(cmd)
            if rc != 0:
                fail(f"build {tag} failed: {err}")

        hashes = {}
        for tag, cmd in [
            ("gcc_o3", [str(ROOT / "bin/psheaf"), "verify"]),
            ("gcc_o0", [str(b_o0), "verify"]),
            ("clang_o3", [str(b_cl), "verify"]),
            ("asan_ubsan", [str(b_as), "verify"]),
            ("glean_true", [str(b_gt), "verify"]),
            ("wasm32", ["node", str(ROOT / "bin/psheaf.mjs"), "verify"]),
        ]:
            rc, out, err = run_cmd(cmd)
            if rc != 0:
                fail(f"verify {tag} failed: {err}")
            if tag == "glean_true":
                m_gt = re.search(r"(\d+) numbers were asked for and (\d+) of them were wrong", err)
                if not m_gt or int(m_gt.group(1)) <= 0 or int(m_gt.group(2)) != 0:
                    fail(f"GLEAN_TRUE gate failed: {err}")
                results["glean_true_asked"] = int(m_gt.group(1))
                results["glean_true_wrong"] = int(m_gt.group(2))
            obj = json.loads(out.strip())
            if obj.get("status") != "PASS":
                fail(f"verify {tag} not PASS: {obj}")
            if obj.get("pass_h_tamper") != "128/128" or obj.get("hwm1_tamper") != "256/256":
                fail(f"tamper gate failed on {tag}: {obj}")
            if obj.get("mdl_nc_rejected") != "64/64":
                fail(f"MDL NC gate failed on {tag}: {obj}")
            hashes[tag] = obj["selftest_hash"]

        if len(set(hashes.values())) != 1:
            fail(f"6-way selftest hash mismatch: {hashes}")
        results["parity_6way_hash"] = next(iter(hashes.values()))

    # 2b. Verify glean 0.8.1 closed-world receipts (closed=true, foreign=[])
    seals = sorted((ROOT / "receipts").glob("seal_*.json"))
    if not seals:
        fail("No receipts/seal_*.json found")
    seal_summary = {}
    for sf in seals:
        sdata = json.loads(sf.read_text())
        if sdata.get("closed") is not True or sdata.get("foreign") != []:
            fail(f"Seal {sf.name} not closed/zero-foreign: {sdata}")
        seal_summary[sf.name] = {"closed": sdata["closed"], "foreign": sdata["foreign"], "laws": len(sdata.get("laws", []))}
    results["glean_seals"] = seal_summary

    # 3. CPU zero-FMA and zero-libm check
    rc, dis, _ = run_cmd(["objdump", "-d", str(ROOT / "bin/psheaf")])
    if rc != 0 or re.search(r"\b(?:v?fmadd|v?fmsub|v?fnmadd|v?fnmsub)\b", dis):
        fail("CPU FMA instruction detected in bin/psheaf")
    rc, ldd_out, _ = run_cmd(["ldd", str(ROOT / "bin/psheaf")])
    if rc != 0 or "libm.so" in ldd_out:
        fail("libm.so dependency detected in bin/psheaf")
    results["cpu_zero_fma_and_libm"] = True

    # 4. WASM size <= 16 KiB
    wasm_sz = (ROOT / "wasm/psheaf.wasm").stat().st_size
    if wasm_sz > 16384:
        fail(f"wasm size {wasm_sz} > 16384")
    results["wasm_bytes"] = wasm_sz

    # 5. Constant-memory PeakRSS scaling (ops=24000 vs ops=240000 via in-process getrusage)
    def measure_rss_kb(ops_n):
        rc_m, out_m, err_m = run_cmd([str(ROOT / "bin/psheaf"), "bench", "--ops", str(ops_n)])
        if rc_m != 0:
            fail(f"rss bench {ops_n} failed: {err_m}")
        return int(json.loads(out_m.strip())["peak_rss_kb"])

    rss_small = measure_rss_kb(24000)
    rss_large = measure_rss_kb(240000)
    ratio = rss_large / max(rss_small, 1)
    if ratio > 1.05 or rss_large > 12288:
        fail(f"PeakRSS ratio {ratio:.4f} or rss {rss_large} KiB out of roofline")
    results["peak_rss_small_kb"] = rss_small
    results["peak_rss_large_kb"] = rss_large
    results["peak_rss_ratio"] = round(ratio, 4)

    # 6. Adversarial malformed, truncated, trailing-garbage & tampered HWM1 stdin pipe rejection (fail-closed)
    bad_frames = [
        ("tampered_zero", "00" * 64 + "\n"),
        ("truncated_half", "00" * 32 + "\n"),
        ("trailing_garbage", "00" * 64 + "ff\n"),
    ]
    for btag, bdata in bad_frames:
        rc_bad, _, _ = run_cmd([str(ROOT / "bin/psheaf"), "verify", "--hwm1-stdin"], stdin_data=bdata)
        if rc_bad == 0:
            fail(f"adversarial HWM1 frame ({btag}) accepted on stdin!")
    results["hwm1_stdin_tamper_rejected"] = True

    # 7. GPU SwarmChamber parity & zero hot disk
    gpu_bin = ROOT / "bin/psheaf_gpu"
    if gpu_bin.is_file():
        rc_g, out_g, err_g = run_cmd([str(gpu_bin), "4194304"])
        if rc_g != 0:
            fail(f"GPU run failed: {err_g}")
        gobj = json.loads(out_g.strip())
        if gobj.get("status") != "PASS" or gobj.get("parity_cpu_gpu") != 1 or gobj.get("hot_disk_write_bytes_delta") != 0:
            fail(f"GPU gate failed: {gobj}")
        results["gpu_swarm"] = gobj

    # 8. Pure-kernel Lean 4.37.1 proof spine
    lean_bin = shutil.which("lean") or str(Path.home() / ".elan" / "bin" / "lean")
    rc_l, out_l, err_l = run_cmd([lean_bin, "-DwarningAsError=true", str(ROOT / "lean/PsheafProofs.lean")])
    if rc_l != 0 or "sorryAx" in (out_l + err_l):
        fail(f"Lean gate failed: {out_l}\n{err_l}")
    results["lean_theorems_verified"] = len(re.findall(r"^'PsheafProofs\.", out_l, re.M))

    print(json.dumps({"status": "PASS", "tool": "psheaf", **results}, indent=2))


if __name__ == "__main__":
    main()
