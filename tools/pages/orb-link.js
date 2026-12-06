// The Orb's USB conversation (src/orb_link.cpp), for the update page.
//
// "?orb <command>\n" goes out, exactly one "!orb {json}\n" comes back, and the Orb never
// speaks unless spoken to. Everything else on the port is the Orb's log, which is skipped.
// Themes travel as put-begin / put-data / put-end, each line acknowledged before the next,
// because the Orb's USB receive queue drops whatever does not fit: there is no other flow
// control on this port. Kept apart from index.html so tools can drive it without a page.

const enc = new TextEncoder();

export class OrbLink {
  constructor(port) { this.port = port; this.lines = []; this.waiters = []; this.buf = ""; this.closed = false; }

  async open() {
    await this.port.open({ baudRate: 115200 });
    // Both lines released in ONE request: on the ESP32-S3's USB-Serial-JTAG, RTS high with
    // DTR low resets the chip, so dropping them one after the other could restart the Orb.
    try { await this.port.setSignals({ dataTerminalReady: false, requestToSend: false }); } catch (e) {}
    this.writer = this.port.writable.getWriter();
    this.reader = this.port.readable.getReader();
    this.pump = this.readLoop();
  }

  async readLoop() {
    const dec = new TextDecoder();
    try {
      for (;;) {
        const { value, done } = await this.reader.read();
        if (done) break;
        this.buf += dec.decode(value, { stream: true });
        let nl;
        while ((nl = this.buf.indexOf("\n")) >= 0) {
          const line = this.buf.slice(0, nl); this.buf = this.buf.slice(nl + 1);
          const at = line.indexOf("!orb ");
          if (at < 0) continue;
          let msg; try { msg = JSON.parse(line.slice(at + 5)); } catch (e) { continue; }
          const w = this.waiters.shift();
          if (w) w(msg); else this.lines.push(msg);
        }
      }
    } catch (e) { /* port went away (the Orb restarted) */ }
    this.closed = true;
    for (const w of this.waiters.splice(0)) w(null);
  }

  // One request, one reply. Replies left over from an earlier request that timed out are
  // dropped first, so they cannot be taken for this one's.
  async cmd(line, timeoutMs = 8000) {
    if (this.closed) throw new Error("Die Verbindung zum Orb ist weg.");
    this.lines.length = 0;
    let timer;
    const reply = new Promise((res) => {
      const w = (m) => { clearTimeout(timer); res(m); };
      this.waiters.push(w);
      timer = setTimeout(() => { const i = this.waiters.indexOf(w); if (i >= 0) this.waiters.splice(i, 1); res(null); }, timeoutMs);
    });
    await this.writer.write(enc.encode("?orb " + line + "\n"));
    return reply;
  }

  // The Orb answers once its setup has finished, which after a flash or a theme switch is
  // up to half a minute. Ask again every two seconds until then.
  async hello(totalMs = 60000) {
    const end = Date.now() + totalMs;
    while (Date.now() < end) {
      const h = await this.cmd("hello", 2000);
      if (h && h.ok && h.product) {
        await new Promise((r) => setTimeout(r, 400));   // a second answer to an earlier ask
        this.lines.length = 0;
        return h;
      }
    }
    return null;
  }

  async close() {
    try { await this.reader.cancel(); } catch (e) {}
    try { this.reader.releaseLock(); } catch (e) {}
    try { this.writer.releaseLock(); } catch (e) {}
    try { await this.port.close(); } catch (e) {}
  }
}

// An .orb file (tools/make-orb-bundles.py): "ORBTHM01", slug, then name/size/bytes per file.
export function parseOrb(buf) {
  const v = new DataView(buf.buffer, buf.byteOffset, buf.byteLength), dec = new TextDecoder();
  if (dec.decode(buf.subarray(0, 8)) !== "ORBTHM01") throw new Error("Das ist keine Orb-Theme-Datei.");
  let at = 8;
  const sl = v.getUint16(at, true); at += 2;
  const slug = dec.decode(buf.subarray(at, at + sl)); at += sl;
  const n = v.getUint16(at, true); at += 2;
  const files = [];
  for (let i = 0; i < n; i++) {
    const nl = v.getUint16(at, true); at += 2;
    const name = dec.decode(buf.subarray(at, at + nl)); at += nl;
    const dl = v.getUint32(at, true); at += 4;
    if (at + dl > buf.length) throw new Error("Die Theme-Datei ist unvollständig.");
    files.push({ name, data: buf.subarray(at, at + dl) }); at += dl;
  }
  // _installed last, always: the Orb lists only a folder that has it, so a transfer that
  // dies halfway leaves an invisible folder rather than half a theme in the picker.
  files.sort((a, b) => (a.name === "_installed") - (b.name === "_installed"));
  return { slug, files };
}

function b64(bytes) {
  let s = "";
  for (let i = 0; i < bytes.length; i += 0x2000) s += String.fromCharCode.apply(null, bytes.subarray(i, i + 0x2000));
  return btoa(s);
}

// Write one theme to /themes/<slug>/ on the Orb's card. chunk is what hello offered (288 on
// firmware before 2.41.0). progress(bytesDone, bytesTotal, fileName).
export async function installTheme(link, theme, chunk, progress) {
  const total = theme.files.reduce((n, f) => n + f.data.length, 0);
  let done = 0;
  for (const f of theme.files) {
    let lastErr = "";
    for (let attempt = 0; ; attempt++) {
      if (attempt === 3) throw new Error(f.name + ": " + lastErr);
      const r = await link.cmd(`put-begin ${theme.slug} ${f.name} ${f.data.length}`, 25000);
      if (!r || !r.ok) {
        lastErr = (r && r.error) || "keine Antwort";
        if (r && r.error === "no SD card") throw new Error("Im Orb steckt keine SD-Karte.");
        continue;
      }
      let ok = true;
      for (let i = 0; i < f.data.length; i += chunk) {
        const part = f.data.subarray(i, i + chunk);
        const d = await link.cmd("put-data " + b64(part), 10000);
        if (!d || !d.ok || d.n !== i + part.length) { ok = false; lastErr = (d && d.error) || "keine Antwort"; break; }
        progress(done + i + part.length, total, f.name);
      }
      if (!ok) continue;
      const e = await link.cmd("put-end", 25000);
      if (e && e.ok && e.bytes === f.data.length) break;
      lastErr = (e && e.error) || "keine Antwort";
    }
    done += f.data.length;
    progress(done, total, f.name);
  }
}
