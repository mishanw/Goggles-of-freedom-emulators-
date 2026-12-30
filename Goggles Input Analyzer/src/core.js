// Goggles Input Analyzer: reading logs and comparing antennas. MIT licence.
// A run is { name, sub, kind, goggles, rows:[{ t, sig, lev:[4], hb:[l,r]|null, lost }], notes:[] }.
// lev is each receiver's level in dB, in the radio's own order 0 1 2 3; null = not known, floor[i] = under what the log can show.
const Core = (() => {
  const med = a => { if (!a.length) return NaN; const b = [...a].sort((x, y) => x - y), m = b.length >> 1; return b.length % 2 ? b[m] : (b[m - 1] + b[m]) / 2 }
  const dB = x => 10 * Math.log10(x), lin = x => 10 ** (x / 10)
  const sum = a => a.reduce((x, y) => x + y, 0)

  // ---- radio.log of the Analog mod for Goggles 3 and N3: a line every 10 s with each receiver's share of the power ----
  const LINE = /^(\d{4}-\d\d-\d\d) (\d\d):(\d\d):(\d\d) t=(\d+) (\d+) MHz bw=(\d+) .*?synced=(\d+)% .*?signal_db=(-?\d+) gain=(-?\d+)/
  function radioLog(text, name) {
    const runs = []; let run = null, last = null, bad = 0, noFour = 0
    for (const l of text.split(/\r?\n/)) {
      const m = LINE.exec(l); if (!m) { if (l.includes(' MHz bw=')) bad++; continue }
      const day = m[1], s = +m[2] * 3600 + +m[3] * 60 + +m[4], t = +m[5]
      const sh = /antennas (\d+)\/(\d+)\/(\d+)\/(\d+) %/.exec(l), hb = /headband (\d+)\/(\d+) %/.exec(l), n3 = /\| cp [\d.]+ at most, align/.test(l)
      if (!sh) { noFour++; continue }
      if (!run || t <= last.t || Math.abs(s - last.s - (t - last.t)) > 15 || +m[6] !== run.mhz || day !== last.day) {
        run = { kind: 'analog', goggles: n3 ? 'n3' : 'g3', mhz: +m[6], day, clock: `${m[2]}:${m[3]}`, rows: [], notes: [] }; runs.push(run)
      }
      last = { t, day, s }
      const p = sh.slice(1, 5).map(Number), top = Math.max(...p), sig = +m[9]
      run.rows.push({ t, sig, synced: +m[8], share: p, hb: hb ? [+hb[1], +hb[2]] : null, floor: p.map(x => x < 1),
        lev: p.map(x => sig + dB(Math.max(x, .5) / Math.max(top, 1))) })
    }
    if (!runs.length) throw Error(noFour ? `${name}: this log has no strength for each antenna. In the Analog mod set "antennas" to "All four" and record again.` : `${name}: no Analog radio.log lines found in this file.`)
    for (const r of runs) { r.name = `${r.day} ${r.clock}, ${r.mhz} MHz`; r.sub = `${r.rows.length} readings, ${name}` }
    if (bad) runs[0].notes.push(`${bad} lines could not be read and were left out.`)
    return runs
  }

  // ---- DJI's own radio log S2Whole-*.log. Layout worked out from published code and one unlinked pair of goggles ----
  function s2whole(buf, name) {
    const d = new DataView(buf), n = d.byteLength, sec = new Map(); let i = 0, any = 0, hits = 0, t0 = null
    while (i + 16 <= n) {
      const mg = d.getUint16(i, true), ln = d.getUint16(i + 2, true)
      if ((mg === 0x64f5 || mg === 0x64f6) && ln >= 16 && ln <= 4096 && i + ln <= n) {
        any++
        if (ln >= 70 && d.getUint16(i + 16, true) === 0x6085) {
          hits++
          const at = i + 20, t = d.getUint32(i + 4, true); if (t0 === null) t0 = t
          if (d.getInt16(at + 32, true) === 15) {            // all four receivers on
            const k = Math.floor((t - t0) / 1000); let a = sec.get(k); if (!a) sec.set(k, a = [[], [], [], []])
            for (let r = 0; r < 4; r++) { const v = d.getInt16(at + 14 + 4 * r, true); if (v > -127 && v < 20) a[r].push(v) }
          }
        }
        i += ln
      } else i++
    }
    if (!any) throw Error(`${name}: this is not a DJI S2Whole radio log.`)
    if (!hits) throw Error(`${name}: a DJI radio log, but without the strength records (0x6085). Some firmware versions don't write them.`)
    const rows = [...sec].sort((a, b) => a[0] - b[0]).filter(([, a]) => a.every(x => x.length > 20)).map(([k, a]) => { const lev = a.map(med), jump = Math.max(...a.map((x, i) => med(x.map(v => Math.abs(v - lev[i]))))); return { t: k, sig: Math.max(...lev), jump, lev, floor: [0, 0, 0, 0].map(() => false), hb: null } })
    if (!rows.length) throw Error(`${name}: no moment with all four receivers on.`)
    const r = { kind: 'dji', goggles: null, name: name.replace(/\.log$/i, ''), sub: `${rows.length} seconds, DJI radio log`, rows, notes: [] }
    r.notes.push(med(rows.map(x => x.jump)) > 8 ? 'The levels jump about within each second, as in every log we have seen without a connected drone. Such a log says nothing about the antennas.' : 'We have never tested a DJI log with a connected drone. Treat this result as a hint.')
    return [r]
  }

  // ---- Black Hole Recorder (tgbb-0.2 .csv), strengths handed in by a radio mod ----
  const RX = { rx_middle_0: [0], rx_middle_1: [1], rx_left_fold: [2, 0, 0], rx_left_band: [2, 0, 100], rx_right_fold: [3, 1, 0], rx_right_band: [3, 1, 100] }
  function tgbb(text, name) {
    const L = text.split(/\r?\n/), sec = new Map()
    for (const l of L) {
      const c = l.split(','); if (c[1] !== 'metric' || !RX[c[2]] || c[5] !== 'ok' || c[3] === '') continue
      const v = Number(c[3]), t = Number(c[0]); if (!Number.isFinite(v) || !Number.isFinite(t)) continue
      const k = Math.floor(t / 1000), [r, side, on] = RX[c[2]]; let a = sec.get(k); if (!a) sec.set(k, a = { p: [[], [], [], []], hb: [[], []] })
      a.p[r].push(v); if (side !== undefined) a.hb[side].push(on)
    }
    const rows = [...sec].sort((a, b) => a[0] - b[0]).filter(([, a]) => a.p.every(x => x.length)).map(([k, a]) => { const lev = a.p.map(med); return { t: k, sig: Math.max(...lev), lev, floor: [false, false, false, false], hb: a.hb.map(x => sum(x) / x.length) } })
    if (!rows.length) throw Error(`${name}: no strength of four antennas in this recording (rx_... rows). Bars read from a video are too coarse to use here.`)
    const t0 = rows[0].t; for (const r of rows) r.t -= t0
    return [{ kind: 'recorder', goggles: 'g3', name: name.replace(/\.csv$/i, ''), sub: `${rows.length} seconds, Black Hole Recorder`, rows, notes: [] }]
  }

  function read(buf, name) {
    const u = new Uint8Array(buf, 0, Math.min(buf.byteLength, 65536)); let zero = 0; for (const b of u) if (!b) zero++
    if (zero > 8) return s2whole(buf, name)
    const text = new TextDecoder().decode(buf)
    return /tgbb-0\.\d/.test(text.slice(0, 4000)) ? tgbb(text, name) : radioLog(text, name)
  }

  // ---- Compare ----
  // want: for the left and the right receiver of the Goggles 3, which antenna counts: 'fold' or 'band' (others: null)
  function usable(run, want) {
    return run.rows.filter(r => !want || [0, 1].every(s => { const on = r.hb ? r.hb[s] : 0; return want[s] === 'band' ? on >= 95 : on <= 5 }))
  }
  const spread = a => { const m = med(a); return 1.253 * 1.4826 * med(a.map(x => Math.abs(x - m))) / Math.sqrt(a.length) }
  // Both recordings make the same quarter turns in the same order, so quarter is compared with quarter. Otherwise all at once.
  function quarters(run, rows) {
    const t0 = run.rows[0].t, len = run.rows.at(-1).t - t0 || 1, q = [[], [], [], []]
    for (const r of rows) q[Math.min(3, Math.floor((r.t - t0) / len * 4))].push(r)
    return { q, len }
  }
  function diff(b, a, f) {
    const parts = b.map((x, k) => [x.map(f), a[k].map(f)]), each = parts.map(([x, y]) => med(y) - med(x))
    return { d: sum(each) / each.length, each, se: Math.sqrt(sum(parts.map(([x, y]) => spread(x) ** 2 + spread(y) ** 2))) / each.length }
  }
  const ALLOW = 1          // dB: our allowance for what two honest recordings differ by
  function compare(before, after, changed, want) {
    const B = usable(before, want), A = usable(after, want), refs = [0, 1, 2, 3].filter(i => !changed[i]), out = { nB: B.length, nA: A.length, ref: refs.length > 0, warn: [], rx: [] }
    if (before === after) out.warn.push('Before and after are the same recording. Pick two different ones.')
    if (!B.length || !A.length) { out.empty = `${!B.length ? 'Before' : 'After'}: no reading with the chosen antennas in use. On Goggles 3 the mod switches sides by itself; see "Record it" for how to hold it on the fold-outs.`; return out }
    const qb = quarters(before, B), qa = quarters(after, A), byQ = [...qb.q, ...qa.q].every(x => x.length >= 3) && Math.abs(qb.len / qa.len - 1) < .25, PB = byQ ? qb.q : [B], PA = byQ ? qa.q : [A]
    const rel = (r, i) => { const o = refs.filter(x => x !== i); return o.length ? r.lev[i] - sum(o.map(x => r.lev[x])) / o.length : r.lev[i] }
    for (let i = 0; i < 4; i++) {
      const x = diff(PB, PA, r => rel(r, i)), fb = B.filter(r => r.floor[i]).length * 2 >= B.length, fa = A.filter(r => r.floor[i]).length * 2 >= A.length
      const round = rows => rows[0].share ? med(rows.map(r => 4.34 * .29 / Math.max(r.share[i], .5))) : .1
      const d = x.d, pm = ALLOW + 2 * x.se + Math.hypot(round(B), round(A))
      out.rx.push({ d, pm, each: byQ ? x.each : null, floor: fb && fa ? 'both' : fb ? 'before' : fa ? 'after' : '', ref: !changed[i], verdict: fb && fa ? 'unknown' : Math.abs(d) <= pm ? 'same' : d > 0 ? 'better' : 'worse' })
    }
    const all = r => dB(sum(r.lev.map(lin))) - (refs.length ? sum(refs.map(x => r.lev[x])) / refs.length : 0), xa = diff(PB, PA, all)
    out.all = { d: xa.d, pm: ALLOW + 2 * xa.se }
    out.all.verdict = Math.abs(out.all.d) <= out.all.pm ? 'same' : out.all.d > 0 ? 'better' : 'worse'
    const sB = med(B.map(r => r.sig)), sA = med(A.map(r => r.sig)); out.sig = [sB, sA]
    const per = before.kind === 'analog' ? 6 : 30, unit = before.kind === 'analog' ? 'readings (10 seconds each)' : 'seconds'
    if (Math.min(B.length, A.length) < per) out.warn.push(`Short recording: ${B.length} and ${A.length} usable ${unit}. Use at least ${per}, better four times that.`)
    if (before.kind !== after.kind) out.warn.push('The two recordings come from different kinds of log. Their numbers cannot be compared.')
    if (before.mhz && after.mhz && before.mhz !== after.mhz) out.warn.push(`Different channels: ${before.mhz} and ${after.mhz} MHz. Antennas differ between channels, so use the same one.`)
    if (!refs.length) out.warn.push('Every antenna was changed, so nothing is left to measure against. These numbers also move with distance, position and transmitter power. Change one antenna at a time if you can.')
    if (refs.length > 1 && refs.some(i => out.rx[i].verdict !== 'same')) out.warn.push('The untouched antennas changed against each other too. Goggles, head or transmitter were probably placed differently. Repeat both recordings.')
    if (refs.length && before.kind === 'analog' && Math.abs(sA - sB) > 6) out.warn.push(`The strongest signal differs by ${Math.abs(sA - sB).toFixed(0)} dB between the recordings. Check distance and transmitter power.`)
    if (before.kind === 'analog') {
      if (Math.min(sB, sA) < -65) out.warn.push('Weak signal: noise fills up the weaker antennas and makes differences look smaller than they are. Move the transmitter closer.')
      if (Math.max(sB, sA) > -25) out.warn.push('Very strong signal: the receivers may be overloaded. Move the transmitter further away or turn it down.')
    }
    for (const r of [before, after]) out.warn.push(...r.notes)
    return out
  }

  // Goggles 2, or anyone without a log: the same spots with the old and the new antenna, picture bitrate read off the screen
  function spots(list) {
    const p = list.filter(([b, a]) => Number.isFinite(b) && Number.isFinite(a)), d = p.map(([b, a]) => a - b), up = d.filter(x => x > 0).length, down = d.filter(x => x < 0).length
    return { n: p.length, up, down, d: med(d), verdict: p.length < 5 ? 'few' : up === p.length ? 'better' : down === p.length ? 'worse' : 'same' }
  }
  return { read, radioLog, s2whole, tgbb, compare, usable, spots, med }
})()
if (typeof module !== 'undefined') module.exports = Core
