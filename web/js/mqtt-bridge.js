// ============================================================================
// Smart Adhan & Quran — Zero-Dependency Browser MQTT 3.1.1 over WSS Bridge
// Uses native browser WebSocket (subprotocol 'mqtt') + Web Crypto HMAC-SHA256.
// No external CDN script required (immune to unpkg/CORS/adblock/polyfill issues).
// Credentials (wsUrl, prefix, secret) are loaded dynamically from locked
// Owner-UID Firebase RTDB /devices/.../mqtt.json. Zero OTA commands over MQTT.
// ============================================================================

const ALLOWED_ACTIONS = new Set([
  'play',
  'pause',
  'resume',
  'stop',
  'next',
  'prev',
  'volume',
  'boost',
  'seek',
  'testAdhan'
]);

const enc = new TextEncoder();
const dec = new TextDecoder();

function encUtf8Str(str) {
  const bytes = enc.encode(str);
  const out = new Uint8Array(2 + bytes.length);
  out[0] = (bytes.length >> 8) & 0xff;
  out[1] = bytes.length & 0xff;
  out.set(bytes, 2);
  return out;
}

function encVarLen(n) {
  const out = [];
  let v = n;
  do {
    let digit = v & 0x7f;
    v >>= 7;
    if (v > 0) digit |= 0x80;
    out.push(digit);
  } while (v > 0);
  return out;
}

function buildPacket(fixedHeader, varHeader, payload) {
  const vh = varHeader || new Uint8Array(0);
  const pl = payload || new Uint8Array(0);
  const remLenBytes = encVarLen(vh.length + pl.length);
  const buf = new Uint8Array(1 + remLenBytes.length + vh.length + pl.length);
  let off = 0;
  buf[off++] = fixedHeader;
  for (let i = 0; i < remLenBytes.length; i++) buf[off++] = remLenBytes[i];
  buf.set(vh, off);
  off += vh.length;
  buf.set(pl, off);
  return buf;
}

function concatBytes(...parts) {
  let total = 0;
  for (const p of parts) total += p.length;
  const out = new Uint8Array(total);
  let off = 0;
  for (const p of parts) {
    out.set(p, off);
    off += p.length;
  }
  return out;
}

async function hmacSha256Hex(secret, message) {
  const key = await crypto.subtle.importKey(
    'raw',
    enc.encode(secret),
    { name: 'HMAC', hash: 'SHA-256' },
    false,
    ['sign']
  );
  const sigBuf = await crypto.subtle.sign('HMAC', key, enc.encode(message));
  return Array.from(new Uint8Array(sigBuf))
    .map((b) => b.toString(16).padStart(2, '0'))
    .join('');
}

export class WebMqttBridge {
  constructor() {
    this.ws = null;
    this.cfg = null;
    this.callbacks = {};
    this.connected = false;
    this.status = 'unconfigured';
    this.lastError = '';
    this.lastCmdId = 0;
    this.packetId = 1;
    this.configKey = '';
    this.pingTimer = null;
    this.reconnectTimer = null;
    this.destroyed = false;
    this.rxBuf = new Uint8Array(0);
  }

  isConnected() {
    return !!(this.connected && this.ws && this.ws.readyState === WebSocket.OPEN && this.cfg);
  }

  getStatus() {
    return this.status;
  }

  getLastError() {
    return this.lastError;
  }

  _setStatus(st, err = '') {
    this.status = st;
    this.lastError = err;
    if (this.callbacks && this.callbacks.onStatus) {
      this.callbacks.onStatus(st, err);
    }
  }

  _clearTimers() {
    if (this.pingTimer) {
      clearInterval(this.pingTimer);
      this.pingTimer = null;
    }
    if (this.reconnectTimer) {
      clearTimeout(this.reconnectTimer);
      this.reconnectTimer = null;
    }
  }

  disconnect() {
    this.destroyed = true;
    this._clearTimers();
    if (this.ws) {
      const ws = this.ws;
      this.ws = null;
      try {
        ws.onopen = ws.onmessage = ws.onerror = ws.onclose = null;
        if (ws.readyState === WebSocket.OPEN || ws.readyState === WebSocket.CONNECTING) {
          ws.close();
        }
      } catch (_) {}
    }
    this.rxBuf = new Uint8Array(0);
    this.connected = false;
    this.configKey = '';
    this.status = this.cfg ? 'disconnected' : 'unconfigured';
  }

  connect(mqttCfg, callbacks = {}) {
    this.callbacks = callbacks || {};
    if (!mqttCfg || !mqttCfg.wsUrl || !mqttCfg.prefix || !mqttCfg.secret) {
      this.cfg = null;
      this.disconnect();
      this._setStatus('unconfigured');
      return;
    }

    const cleanCfg = {
      wsUrl: String(mqttCfg.wsUrl).trim(),
      prefix: String(mqttCfg.prefix).trim().replace(/\/+$/, ''),
      secret: String(mqttCfg.secret).trim()
    };
    const nextKey = `${cleanCfg.wsUrl}|${cleanCfg.prefix}|${cleanCfg.secret.slice(0, 8)}`;
    if (!this.destroyed && this.ws && this.configKey === nextKey &&
        (this.ws.readyState === WebSocket.OPEN || this.ws.readyState === WebSocket.CONNECTING)) {
      return;
    }

    this.disconnect();
    this.destroyed = false;
    this.cfg = cleanCfg;
    this.configKey = nextKey;
    this._openSocket();
  }

  _scheduleReconnect() {
    if (this.destroyed || !this.cfg || this.reconnectTimer) return;
    this.reconnectTimer = setTimeout(() => {
      this.reconnectTimer = null;
      if (!this.destroyed && this.cfg) {
        this._openSocket();
      }
    }, 3000);
  }

  _openSocket() {
    if (this.destroyed || !this.cfg) return;
    this._clearTimers();
    this.rxBuf = new Uint8Array(0);
    this.connected = false;
    this._setStatus('connecting');

    let ws;
    try {
      ws = new WebSocket(this.cfg.wsUrl, ['mqtt']);
      ws.binaryType = 'arraybuffer';
    } catch (err) {
      this._setStatus('error', err?.message || 'ws_init');
      this._scheduleReconnect();
      return;
    }
    this.ws = ws;

    const stateTopic = `${this.cfg.prefix}/state`;
    const lwtTopic = `${this.cfg.prefix}/lwt`;

    ws.onopen = () => {
      if (this.ws !== ws) return;
      const clientId = `saq-web-${Math.random().toString(16).slice(2, 10)}`;
      // MQTT 3.1.1 CONNECT: protocol="MQTT", level=4, flags=0x02 (CleanSession), keepAlive=30s
      const vh = concatBytes(encUtf8Str('MQTT'), new Uint8Array([4, 2, 0, 30]));
      const pl = encUtf8Str(clientId);
      try {
        ws.send(buildPacket(0x10, vh, pl));
      } catch (err) {
        this._setStatus('error', err?.message || 'connect_send');
        try { ws.close(); } catch (_) {}
      }
    };

    ws.onmessage = (ev) => {
      if (this.ws !== ws) return;
      const chunk = new Uint8Array(ev.data);
      this.rxBuf = this.rxBuf.length ? concatBytes(this.rxBuf, chunk) : chunk;
      this._drainPackets(ws, stateTopic, lwtTopic);
    };

    ws.onerror = () => {
      if (this.ws !== ws) return;
      this.connected = false;
      this._setStatus('error', 'ws_error');
    };

    ws.onclose = (ev) => {
      if (this.ws !== ws) return;
      this._clearTimers();
      this.connected = false;
      this.ws = null;
      this._setStatus('disconnected', ev?.code ? `code_${ev.code}` : '');
      this._scheduleReconnect();
    };
  }

  _drainPackets(ws, stateTopic, lwtTopic) {
    while (this.rxBuf.length >= 2) {
      const hdr = this.rxBuf[0];
      const ptype = hdr >> 4;
      const qos = (hdr >> 1) & 0x03;
      const retained = (hdr & 0x01) === 1;

      let idx = 1;
      let mult = 1;
      let remLen = 0;
      let complete = true;
      while (true) {
        if (idx >= this.rxBuf.length) {
          complete = false;
          break;
        }
        const b = this.rxBuf[idx++];
        remLen += (b & 0x7f) * mult;
        if ((b & 0x80) === 0) break;
        mult *= 128;
        if (mult > 128 * 128 * 128 * 128) {
          try { ws.close(); } catch (_) {}
          return;
        }
      }
      if (!complete || this.rxBuf.length < idx + remLen) return;

      const body = this.rxBuf.slice(idx, idx + remLen);
      this.rxBuf = this.rxBuf.slice(idx + remLen);

      if (ptype === 2) {
        // CONNACK
        const rc = body.length >= 2 ? body[1] : 255;
        if (rc === 0) {
          this.connected = true;
          this._setStatus('connected');
          const pid = this.packetId++ & 0xffff;
          const vh = new Uint8Array([(pid >> 8) & 0xff, pid & 0xff]);
          const pl = concatBytes(
            encUtf8Str(stateTopic), new Uint8Array([0]),
            encUtf8Str(lwtTopic), new Uint8Array([0])
          );
          try {
            ws.send(buildPacket(0x82, vh, pl));
          } catch (_) {}

          if (this.pingTimer) clearInterval(this.pingTimer);
          this.pingTimer = setInterval(() => {
            if (this.ws === ws && ws.readyState === WebSocket.OPEN) {
              try { ws.send(new Uint8Array([0xc0, 0x00])); } catch (_) {}
            }
          }, 25000);
        } else {
          this._setStatus('error', `connack_${rc}`);
          try { ws.close(); } catch (_) {}
          return;
        }
      } else if (ptype === 3) {
        // PUBLISH
        if (body.length < 2) continue;
        const tLen = (body[0] << 8) | body[1];
        let pos = 2 + tLen;
        if (pos > body.length) continue;
        const topic = dec.decode(body.slice(2, pos));
        if (qos > 0) pos += 2; // Skip packet identifier if broker ever sets QoS > 0
        if (pos > body.length) continue;
        const text = dec.decode(body.slice(pos));

        if (this.callbacks && this.callbacks.onState) {
          try {
            const data = JSON.parse(text);
            if (topic === stateTopic && data && typeof data === 'object') {
              this.callbacks.onState(data, 'mqtt');
            } else if (topic === lwtTopic && data && data.online === false && !retained) {
              // Ignore stale retained LWT frames so newly opened tabs never flash "Hors ligne"
              // while the clock is actively publishing live state!
              this.callbacks.onState({ online: false, transport: 'mqtt' }, 'lwt');
            }
          } catch (_) {}
        }
      }
      // PINGRESP (13) & SUBACK (9) need no extra handling
    }
  }

  async publishControl(payload, defaults = {}) {
    if (!this.isConnected()) {
      throw new Error('MQTT not connected');
    }
    const action = String(payload.action || '');
    if (!ALLOWED_ACTIONS.has(action)) {
      throw new Error(`Disallowed MQTT action: ${action}`);
    }

    const nowMs = Date.now();
    const cmdId = nowMs > this.lastCmdId ? nowMs : this.lastCmdId + 1;
    this.lastCmdId = cmdId;

    const stationIdx = typeof payload.stationIdx === 'number' ? payload.stationIdx : (defaults.stationIdx ?? -1);
    const volume = typeof payload.volume === 'number' ? payload.volume : -1;
    const rawBoost = typeof payload.volumeBoost === 'number' ? payload.volumeBoost : 0;
    const boostX10 = rawBoost > 0 ? Math.round(rawBoost * 10) : 0;
    const seekSec = typeof payload.seekSec === 'number' ? payload.seekSec : -1;
    const seekPct = typeof payload.seekPct === 'number' ? payload.seekPct : -1;
    const prayerIdx = typeof payload.prayerIdx === 'number' ? payload.prayerIdx : -1;
    const durationSec = Number(payload.durationSec || 0);
    const customUrl = String(payload.customUrl || '');
    const customTitle = String(payload.customTitle || '');
    const customSubtitle = String(payload.customSubtitle || '');

    const canonical = [
      cmdId,
      action,
      stationIdx,
      volume,
      boostX10,
      seekSec,
      seekPct,
      prayerIdx,
      durationSec,
      customUrl,
      customTitle,
      customSubtitle
    ].join('|');

    const sig = await hmacSha256Hex(this.cfg.secret, canonical);
    const cmdTopic = `${this.cfg.prefix}/cmd`;
    const body = JSON.stringify({
      cmdId,
      action,
      stationIdx,
      volume,
      boostX10,
      seekSec,
      seekPct,
      prayerIdx,
      durationSec,
      customUrl,
      customTitle,
      customSubtitle,
      sig
    });

    const vh = encUtf8Str(cmdTopic);
    const pl = enc.encode(body);
    this.ws.send(buildPacket(0x30, vh, pl)); // QoS 0, retain=false
  }
}
