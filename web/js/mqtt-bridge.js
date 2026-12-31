// ============================================================================
// Smart Adhan & Quran — Browser MQTT-over-WSS Bridge (HMAC-SHA256 Signed)
// Credentials (wsUrl, prefix, secret) are NEVER hardcoded here: they are
// loaded dynamically from locked Owner-UID Firebase RTDB /devices/.../mqtt.json.
// Zero OTA commands are ever sent over MQTT (OTA stays strictly Firebase-only).
// ============================================================================

const MQTT_JS_CDN = 'https://unpkg.com/mqtt@5.10.1/dist/mqtt.min.js';
const ALLOWED_ACTIONS = new Set([
  'play',
  'stop',
  'next',
  'prev',
  'volume',
  'boost',
  'seek',
  'testAdhan'
]);

let scriptPromise = null;
function loadMqttLib() {
  if (typeof window !== 'undefined' && window.mqtt && typeof window.mqtt.connect === 'function') {
    return Promise.resolve(window.mqtt);
  }
  if (scriptPromise) return scriptPromise;
  scriptPromise = new Promise((resolve, reject) => {
    const s = document.createElement('script');
    s.src = MQTT_JS_CDN;
    s.async = true;
    s.crossOrigin = 'anonymous';
    s.onload = () => {
      if (window.mqtt && typeof window.mqtt.connect === 'function') {
        resolve(window.mqtt);
      } else {
        reject(new Error('mqtt.js loaded without global window.mqtt'));
      }
    };
    s.onerror = () => {
      scriptPromise = null;
      reject(new Error('Failed to load mqtt.js CDN'));
    };
    document.head.appendChild(s);
  });
  return scriptPromise;
}

const enc = new TextEncoder();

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
    this.client = null;
    this.cfg = null;
    this.connected = false;
    this.status = 'unconfigured';
    this.lastCmdId = 0;
    this.configKey = '';
  }

  isConnected() {
    return !!(this.connected && this.client && this.cfg);
  }

  getStatus() {
    return this.status;
  }

  disconnect() {
    if (this.client) {
      try {
        this.client.end(true);
      } catch (_) {}
      this.client = null;
    }
    this.connected = false;
    this.configKey = '';
    this.status = this.cfg ? 'disconnected' : 'unconfigured';
  }

  async connect(mqttCfg, { onState, onStatus } = {}) {
    if (!mqttCfg || !mqttCfg.wsUrl || !mqttCfg.prefix || !mqttCfg.secret) {
      this.cfg = null;
      this.disconnect();
      this.status = 'unconfigured';
      if (onStatus) onStatus(this.status);
      return;
    }

    const nextKey = `${mqttCfg.wsUrl}|${mqttCfg.prefix}|${mqttCfg.secret.slice(0, 8)}`;
    if (this.client && this.configKey === nextKey) {
      return;
    }

    this.disconnect();
    this.cfg = {
      wsUrl: String(mqttCfg.wsUrl).trim(),
      prefix: String(mqttCfg.prefix).trim().replace(/\/+$/, ''),
      secret: String(mqttCfg.secret).trim()
    };
    this.configKey = nextKey;
    this.status = 'connecting';
    if (onStatus) onStatus(this.status);

    let mqttLib;
    try {
      mqttLib = await loadMqttLib();
    } catch (err) {
      console.warn('[MQTT-Web]', err?.message || err);
      this.status = 'error';
      if (onStatus) onStatus(this.status);
      return;
    }

    const clientId = `saq-web-${Math.random().toString(16).slice(2, 10)}`;
    const stateTopic = `${this.cfg.prefix}/state`;
    const lwtTopic = `${this.cfg.prefix}/lwt`;

    const client = mqttLib.connect(this.cfg.wsUrl, {
      clientId,
      clean: true,
      keepalive: 30,
      reconnectPeriod: 4000,
      connectTimeout: 8000
    });
    this.client = client;

    client.on('connect', () => {
      if (this.client !== client) return;
      this.connected = true;
      this.status = 'connected';
      client.subscribe([stateTopic, lwtTopic], { qos: 0 });
      if (onStatus) onStatus(this.status);
    });

    client.on('reconnect', () => {
      if (this.client !== client) return;
      this.connected = false;
      this.status = 'connecting';
      if (onStatus) onStatus(this.status);
    });

    client.on('offline', () => {
      if (this.client !== client) return;
      this.connected = false;
      this.status = 'offline';
      if (onStatus) onStatus(this.status);
    });

    client.on('close', () => {
      if (this.client !== client) return;
      this.connected = false;
      this.status = 'disconnected';
      if (onStatus) onStatus(this.status);
    });

    client.on('error', (err) => {
      console.warn('[MQTT-Web] error:', err?.message || err);
    });

    client.on('message', (topic, message) => {
      if (this.client !== client || !onState) return;
      try {
        const data = JSON.parse(message.toString());
        if (topic === stateTopic && data && typeof data === 'object') {
          onState(data, 'mqtt');
        } else if (topic === lwtTopic && data && data.online === false) {
          onState({ online: false, transport: 'mqtt' }, 'lwt');
        }
      } catch (_) {}
    });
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

    await new Promise((resolve, reject) => {
      this.client.publish(cmdTopic, body, { qos: 0, retain: false }, (err) => {
        if (err) reject(err);
        else resolve();
      });
    });
  }
}
