#!/usr/bin/env node
/**
 * psheaf — Pure-Softspace Cellular Sheaf Cohomology (H^0, H^1) & Minimal N2 Repair CLI v1.1.0
 * Zero external dependencies; async WebAssembly.instantiate + bidirectional fail-closed HWM1 JS<->WASM seam.
 */
import fs from "node:fs";
import path from "node:path";
import { performance } from "node:perf_hooks";
import { fileURLToPath } from "node:url";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(HERE, "..");
const WASM_PATH = path.join(ROOT, "wasm", "psheaf.wasm");

const HWM1_MAGIC = 0x314d5748;
const PS_KEY = 0x5053484541463031n;
const MASK64 = 0xffffffffffffffffn;

function rotl64(x, r) {
  const s = BigInt(r & 63);
  return s === 0n ? x : (((x << s) | (x >> (64n - s))) & MASK64);
}

function siparxMix(acc, word, key) {
  let v0 = (acc ^ key ^ 0x736f6d6570736575n) & MASK64;
  let v1 = (word ^ 0x646f72616e646f6dn) & MASK64;
  v0 = (v0 + v1) & MASK64; v1 = rotl64(v1, 13) ^ v0; v0 = rotl64(v0, 32);
  v0 = (v0 + v1) & MASK64; v1 = rotl64(v1, 17) ^ v0; v0 = rotl64(v0, 21);
  v0 = (v0 + v1) & MASK64; v1 = rotl64(v1, 16) ^ v0;
  return (v0 ^ v1) & MASK64;
}

function signHwm1Req32(mem, ptr, opcode, fieldMode, epoch, aux, payloadHash, key = PS_KEY) {
  const dv = new DataView(mem.buffer, ptr, 32);
  dv.setUint32(0, HWM1_MAGIC, true);
  dv.setUint8(4, opcode);
  dv.setUint8(5, fieldMode);
  dv.setUint16(6, 1, true);
  dv.setUint32(8, epoch, true);
  dv.setUint32(12, aux, true);
  dv.setBigUint64(16, payloadHash, true);
  const w0 = BigInt(HWM1_MAGIC) | (BigInt(opcode) << 32n) | (BigInt(fieldMode) << 40n) | (1n << 48n);
  const w1 = BigInt(epoch) | (BigInt(aux) << 32n);
  const h = siparxMix(w0, w1, key);
  const mac64 = siparxMix(h, payloadHash, key ^ 0x48574d313332n);
  dv.setBigUint64(24, mac64, true);
}

function verifyHwm1Frame64(mem, ptr, key = PS_KEY) {
  const dv = new DataView(mem.buffer, ptr, 64);
  const magic = dv.getUint32(0, true);
  if (magic !== HWM1_MAGIC) throw new Error(`HWM1 magic mismatch: 0x${magic.toString(16)}`);
  const opcode = dv.getUint8(4);
  const fieldMode = dv.getUint8(5);
  const nVerts = dv.getUint16(6, true);
  const nEdges = dv.getUint16(8, true);
  const dimH0 = dv.getUint16(10, true);
  const dimH1 = dv.getUint16(12, true);
  const repairedCnt = dv.getUint16(14, true);
  const cocycleLo = dv.getBigUint64(16, true);
  const cocycleHi = dv.getBigUint64(24, true);
  const evalCount = dv.getBigUint64(32, true);
  const sinkHash = dv.getBigUint64(40, true);
  const sealL1Lo = dv.getBigUint64(48, true);
  const mac64 = dv.getBigUint64(56, true);

  const w0 = BigInt(magic) | (BigInt(opcode) << 32n) | (BigInt(fieldMode) << 40n) | (BigInt(nVerts) << 48n);
  const w1 = BigInt(nEdges) | (BigInt(dimH0) << 16n) | (BigInt(dimH1) << 32n) | (BigInt(repairedCnt) << 48n);
  let h = siparxMix(w0, w1, key);
  h = siparxMix(h, cocycleLo, key ^ 0x1111111111111111n);
  h = siparxMix(h, cocycleHi, key ^ 0x2222222222222222n);
  h = siparxMix(h, evalCount, key ^ 0x3333333333333333n);
  h = siparxMix(h, sinkHash,  key ^ 0x4444444444444444n);
  const expect = siparxMix(h, sealL1Lo, key ^ 0x48574d313634n);
  if (expect !== mac64) throw new Error("FAIL-CLOSED: outbound WASM HWM1 frame64 MAC mismatch");
  return { dimH0, dimH1, repairedCnt, sinkHash, mac64 };
}

async function loadWasm() {
  const bytes = fs.readFileSync(WASM_PATH);
  const { module, instance } = await WebAssembly.instantiate(bytes, {});
  const imports = WebAssembly.Module.imports(module);
  if (imports.length !== 0) {
    throw new Error(`psheaf.wasm expected 0 imports, found ${imports.length}`);
  }
  return { ex: instance.exports, wasmBytes: bytes.byteLength };
}

function readReport(mem, ptr) {
  const dv = new DataView(mem.buffer, ptr, 48);
  return {
    status: dv.getUint32(0, true) === 1 ? "PASS" : "FAIL",
    f2_errors: dv.getUint32(4, true),
    f65521_errors: dv.getUint32(8, true),
    pass_h_tamper: `${dv.getUint32(12, true)}/${dv.getUint32(16, true)}`,
    hwm1_tamper: `${dv.getUint32(20, true)}/${dv.getUint32(24, true)}`,
    rewind_errors: dv.getUint32(28, true),
    mdl_nc_rejected: `${dv.getUint32(32, true)}/64`,
    selftest_hash: "0x" + (dv.getUint32(36, true) >>> 0).toString(16).padStart(8, "0"),
    cavity_bytes: dv.getUint32(40, true),
    vacuum_skipped: dv.getUint32(44, true),
  };
}

async function main() {
  const args = process.argv.slice(2);
  const cmd = args[0] || "verify";
  const { ex, wasmBytes } = await loadWasm();

  if (cmd === "verify") {
    signHwm1Req32(ex.memory, ex.psheaf_wasm_req32_ptr(), 0x07, 0, 1, 0, 0n);
    const rc = ex.psheaf_wasm_dispatch_hwm1();
    const outFrame = verifyHwm1Frame64(ex.memory, ex.psheaf_wasm_frame64_ptr());
    const rep = readReport(ex.memory, ex.psheaf_wasm_report_ptr());
    console.log(JSON.stringify({
      backend: "wasm32-simd128",
      wasm_bytes: wasmBytes,
      hwm1_js_wasm_verified: true,
      hwm1_out_mac: "0x" + outFrame.mac64.toString(16).padStart(16, "0"),
      ...rep,
    }));
    process.exit(rc === 0 && rep.status === "PASS" ? 0 : 1);
  }
  if (cmd === "bench") {
    let ops = 100000;
    let fmode = 0;
    for (let i = 1; i < args.length; i++) {
      if (args[i] === "--ops" && i + 1 < args.length) ops = Number(args[++i]);
      else if (args[i] === "--f65521") fmode = 1;
    }
    const t0 = performance.now();
    const sink = BigInt.asUintN(64, ex.psheaf_wasm_bench(ops, fmode));
    const dt = performance.now() - t0;
    const rep = readReport(ex.memory, ex.psheaf_wasm_report_ptr());
    console.log(JSON.stringify({
      backend: "wasm32-simd128",
      wasm_bytes: wasmBytes,
      mode: fmode === 0 ? "F2_SWAR" : "F65521_BARRETT",
      ops,
      elapsed_ms: Number(dt.toFixed(3)),
      mops_s: Number((ops / (dt * 1000)).toFixed(3)),
      vacuum_skips: rep.vacuum_skipped,
      sink: "0x" + sink.toString(16).padStart(16, "0"),
    }));
    process.exit(0);
  }
  if (cmd === "demo-paradox") {
    const h1Before = ex.psheaf_wasm_demo_triangle(0);
    verifyHwm1Frame64(ex.memory, ex.psheaf_wasm_frame64_ptr());
    const h1After = ex.psheaf_wasm_demo_triangle(1);
    const outFrame = verifyHwm1Frame64(ex.memory, ex.psheaf_wasm_frame64_ptr());
    console.log(JSON.stringify({
      backend: "wasm32-simd128",
      wasm_bytes: wasmBytes,
      hwm1_js_wasm_verified: true,
      demo: "penrose_triangle_f2",
      dim_h1_before: h1Before,
      dim_h1_after_n2_repair: h1After,
      hwm1_out_mac: "0x" + outFrame.mac64.toString(16).padStart(16, "0"),
    }));
    process.exit(0);
  }
  console.error("Usage: psheaf [verify | bench [--ops N] [--f65521] | demo-paradox]");
  process.exit(1);
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
