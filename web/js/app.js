// ============================================================================
// Smart Adhan & Quran — Application Controller & State Store (v18)
// ============================================================================

import {
  GOVERNORATES,
  CURATED_RECITERS,
  SURAHS,
  POPULAR_SURAHS,
  ADHAN_PRESETS,
  CALC_METHODS,
  PRAYER_KEYS,
  LIBRARY_CATEGORIES,
  DEFAULT_CONFIG,
  normalizeServerUrl,
  loadCachedReciters,
  fetchRecitersCatalog,
  loadCachedRadios,
  fetchRadiosCatalog,
  toBrowserPreviewUrl,
  inferLibraryCategory,
  renderCategoryCoverSvg,
  findGovernorate,
  normalizeOffsets,
  parseHHMMToMin,
  applyOffsetsToPrayers,
  computePrayerTimesLocal,
  computeNextPrayerFromList
} from './data.js';

import {
  getLang,
  setLang,
  applyDocumentDirection,
  applyStaticI18n,
  t,
  tPrayer,
  tDay,
  tDaysMask,
  tCity,
  tReciter,
  tRewaya,
  tSurahName,
  tAdhanPreset,
  tCalcMethod,
  tCategory
} from './i18n.js';

import {
  auth,
  SUPABASE_QUOTA_MB,
  isAuthorizedOwner,
  getOwnerIdToken,
  signInWithGoogle,
  checkRedirectResult,
  signOutUser,
  watchAuth,
  subscribeDeviceStreams,
  subscribeMqttConfig,
  writeControlCommand,
  writeConfig,
  writeLibrary,
  writeYtHistory,
  writeOtaCommand,
  clearOtaCommand,
  uploadMp3ToSupabase,
  deleteMp3FromSupabase
} from './firebase-api.js';
import { WebMqttBridge } from './mqtt-bridge.js?v=18.8';

const mqttBridge = new WebMqttBridge();

// ==================== LOCAL PREFS & STATE STORE ====================
const THEME_KEY = 'smart_adhan_theme';
const FAV_KEY = 'smart_adhan_favorites';
const OFFSETS_KEY = 'smart_adhan_prayer_offsets';
const RECITER_KEY = 'smart_adhan_reciter_key';

const initialReciters = loadCachedReciters().items;
const initialRadios = loadCachedRadios().items;

const store = {
  config: structuredClone(DEFAULT_CONFIG),
  deviceState: {},
  ytHistory: [],
  mp3Library: [],
  reciters: initialReciters.length ? initialReciters : CURATED_RECITERS,
  selectedReciterKey: loadSavedReciterKey(),
  apiRadios: initialRadios,
  libCategoryFilter: 'all',
  pendingDeleteId: null,
  favorites: loadFavorites(),
  theme: loadTheme(),
  activeTab: 'home',
  audioSeg: 'surahs',
  optimistic: null,
  volDragging: false,
  volLockUntilMs: 0,
  lastSentVol: null,
  seekDragging: false,
  localElapsedSec: 0,
  localDurationSec: 0,
  localIsLive: true,
  lastSeekSentMs: 0,
  lastOnlineStatus: null,
  lastPrayerRowKey: '',
  libUploading: false,
  ytPreparing: false,
  currentYtPreview: null,
  cloudOtaBusy: false,
  cloudOtaStartedAt: 0,
  cloudOtaPrevVer: '',
  cloudOtaSawReboot: false,
  sleep: { mode: 'off', endAt: 0, startTitle: '' },
  // Local browser audio preview (for Adhan presets & My MP3s without interrupting clock)
  previewAudio: null,
  previewId: null,
  unsubStreams: null,
  unsubMqtt: null,
  mqttStatus: 'unconfigured',
  mqttError: '',
  lastMqttRxAtMs: 0
};

function loadSavedReciterKey() {
  try {
    return localStorage.getItem(RECITER_KEY) || CURATED_RECITERS[0].key;
  } catch (_) {
    return CURATED_RECITERS[0].key;
  }
}

function getSelectedReciter() {
  return (
    store.reciters.find((r) => r.key === store.selectedReciterKey) ||
    store.reciters[0] ||
    CURATED_RECITERS[0]
  );
}

function selectReciterByKey(key) {
  const found = store.reciters.find((r) => r.key === key);
  if (!found) return;
  store.selectedReciterKey = found.key;
  try { localStorage.setItem(RECITER_KEY, found.key); } catch (_) {}
  renderReciterHeader();
  renderReciterQuickChips();
  renderSurahs();
  renderHomeShelf();
}

function loadTheme() {
  try {
    const saved = localStorage.getItem(THEME_KEY);
    if (saved === 'light' || saved === 'dark') return saved;
  } catch (_) {}
  return 'dark';
}

function applyTheme(theme) {
  store.theme = theme === 'light' ? 'light' : 'dark';
  document.documentElement.setAttribute('data-theme', store.theme);
  const meta = document.getElementById('meta-theme-color');
  if (meta) meta.setAttribute('content', store.theme === 'light' ? '#F5F1E8' : '#06120F');
  try { localStorage.setItem(THEME_KEY, store.theme); } catch (_) {}
  document.querySelectorAll('#theme-seg .seg-btn').forEach((b) => {
    b.classList.toggle('active', b.dataset.themeVal === store.theme);
  });
}

function loadFavorites() {
  try {
    const parsed = JSON.parse(localStorage.getItem(FAV_KEY) || '{}');
    return {
      surahs: Array.isArray(parsed.surahs) ? parsed.surahs.map(Number) : [],
      stations: Array.isArray(parsed.stations) ? parsed.stations : [],
      library: Array.isArray(parsed.library) ? parsed.library : []
    };
  } catch (_) {
    return { surahs: [], stations: [], library: [] };
  }
}

function saveFavorites() {
  try { localStorage.setItem(FAV_KEY, JSON.stringify(store.favorites)); } catch (_) {}
}

function loadLocalOffsets() {
  try {
    return normalizeOffsets(JSON.parse(localStorage.getItem(OFFSETS_KEY) || 'null'));
  } catch (_) {
    return [0, 0, 0, 0, 0];
  }
}

function saveLocalOffsets(offsets) {
  try { localStorage.setItem(OFFSETS_KEY, JSON.stringify(normalizeOffsets(offsets))); } catch (_) {}
}

// ==================== HELPERS ====================
const $ = (id) => document.getElementById(id);

function escHtml(str) {
  return String(str ?? '').replace(/[&<>"']/g, (m) => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
  }[m]));
}

function toast(msg) {
  const el = $('toast');
  if (!el) return;
  el.textContent = msg;
  el.classList.add('show');
  clearTimeout(el._t);
  el._t = setTimeout(() => el.classList.remove('show'), 2600);
}

function fmtHMS(sec) {
  sec = Math.max(0, Math.floor(sec));
  const h = String(Math.floor(sec / 3600)).padStart(2, '0');
  const m = String(Math.floor((sec % 3600) / 60)).padStart(2, '0');
  const s = String(sec % 60).padStart(2, '0');
  return `${h}:${m}:${s}`;
}

function fmtMS(sec) {
  sec = Math.max(0, Math.floor(sec));
  if (sec >= 3600) return fmtHMS(sec);
  const m = String(Math.floor(sec / 60)).padStart(2, '0');
  const s = String(sec % 60).padStart(2, '0');
  return `${m}:${s}`;
}

function updateRangeUI(el, lblId = null) {
  if (!el) return;
  const min = Number(el.min || 0);
  const max = Number(el.max || 100);
  const val = Number(el.value || 0);
  const pct = max > min ? ((val - min) / (max - min)) * 100 : 0;
  el.style.setProperty('--pct', `${pct.toFixed(1)}%`);
  if (lblId && $(lblId)) $(lblId).textContent = String(val);
}

function setBanner(el, state, text) {
  if (!el) return;
  if (!state || !text) {
    el.className = 'status-banner';
    el.innerHTML = '';
    return;
  }
  const spin = state === 'busy' ? '<span class="spinner"></span>' : '';
  el.className = `status-banner show ${state === 'ok' ? 'ok' : (state === 'err' ? 'err' : '')}`;
  el.innerHTML = `${spin}<span>${escHtml(text)}</span>`;
}

function starIcon(filled) {
  return filled
    ? '<svg width="16" height="16" viewBox="0 0 24 24" fill="currentColor"><polygon points="12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2"/></svg>'
    : '<svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polygon points="12 2 15.09 8.26 22 9.27 17 14.14 18.18 21.02 12 17.77 5.82 21.02 7 14.14 2 9.27 8.91 8.26 12 2"/></svg>';
}

const TRASH_SVG = '<svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polyline points="3 6 5 6 21 6"/><path d="M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6"/><path d="M10 11v6M14 11v6"/></svg>';
const EDIT_SVG = '<svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 20h9"/><path d="M16.5 3.5a2.121 2.121 0 0 1 3 3L7 19l-4 1 1-4L16.5 3.5z"/></svg>';
const HEADPHONE_SVG = '<svg width="15" height="15" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 18v-6a9 9 0 0 1 18 0v6"/><path d="M21 19a2 2 0 0 1-2 2h-1a2 2 0 0 1-2-2v-3a2 2 0 0 1 2-2h3zM3 19a2 2 0 0 0 2 2h1a2 2 0 0 0 2-2v-3a2 2 0 0 0-2-2H3z"/></svg>';
const STOP_SQ_SVG = '<svg width="14" height="14" viewBox="0 0 24 24" fill="currentColor"><rect x="6" y="6" width="12" height="12" rx="2"/></svg>';
const SPEAKER_SVG = '<svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polygon points="11 5 6 9 2 9 2 15 6 15 11 19 11 5"/><path d="M15.54 8.46a5 5 0 0 1 0 7.07"/><path d="M19.07 4.93a10 10 0 0 1 0 14.14"/></svg>';

// ==================== IN-BROWSER AUDIO PREVIEW (PHONE SPEAKER) ====================
function stopLocalPreview() {
  if (store.previewAudio) {
    try {
      store.previewAudio.pause();
      store.previewAudio.src = '';
    } catch (_) {}
    store.previewAudio = null;
  }
  store.previewId = null;
  updatePreviewButtonsUI();
}

function toggleLocalPreview(previewId, rawUrl) {
  if (store.previewId === previewId && store.previewAudio) {
    stopLocalPreview();
    return;
  }
  stopLocalPreview();
  const url = toBrowserPreviewUrl(rawUrl);
  if (!url) return;

  const audio = new Audio(url);
  audio.preload = 'auto';
  store.previewAudio = audio;
  store.previewId = previewId;
  updatePreviewButtonsUI();

  audio.onended = () => stopLocalPreview();
  audio.onerror = () => {
    stopLocalPreview();
    toast(t('toastPreviewError'));
  };
  audio.play().catch(() => {
    stopLocalPreview();
    toast(t('toastPreviewError'));
  });
}

function updatePreviewButtonsUI() {
  const mainBtn = $('btn-preview-adhan');
  const fajrBtn = $('btn-preview-fajr');
  if (mainBtn) {
    const on = store.previewId === 'adhan-main';
    mainBtn.classList.toggle('playing', on);
    mainBtn.innerHTML = on ? STOP_SQ_SVG : SPEAKER_SVG;
    mainBtn.title = on ? t('stopPreview') : t('previewLocal');
  }
  if (fajrBtn) {
    const on = store.previewId === 'adhan-fajr';
    fajrBtn.classList.toggle('playing', on);
    fajrBtn.innerHTML = on ? STOP_SQ_SVG : SPEAKER_SVG;
    fajrBtn.title = on ? t('stopPreview') : t('previewLocal');
  }
  document.querySelectorAll('[data-lib-preview]').forEach((btn) => {
    const on = store.previewId === `lib:${btn.dataset.libPreview}`;
    btn.classList.toggle('preview-playing', on);
    btn.innerHTML = on ? STOP_SQ_SVG : HEADPHONE_SVG;
    btn.title = on ? t('stopPreview') : t('previewLocal');
  });
}

// ==================== CLOCK PRESENCE & OPTIMISTIC STATE ====================
function getClockAgeSec() {
  if (store.deviceState.transport === 'mqtt' && store.lastMqttRxAtMs > 0) {
    return Math.max(0, Math.floor((Date.now() - store.lastMqttRxAtMs) / 1000));
  }
  const lastSeen = Number(store.deviceState.lastSeen || 0);
  return lastSeen > 0 ? Math.max(0, Math.floor(Date.now() / 1000) - lastSeen) : 999999;
}

function getClockStatus() {
  if (!store.deviceState.online) return 'offline';
  if (store.deviceState.transport === 'mqtt' && store.lastMqttRxAtMs > 0) {
    const rxAge = Math.max(0, Math.floor((Date.now() - store.lastMqttRxAtMs) / 1000));
    if (rxAge <= 45) return 'online';
    if (rxAge <= 120) return 'syncing';
    return 'offline';
  }
  if (!Number(store.deviceState.lastSeen || 0)) return 'offline';
  const age = getClockAgeSec();
  if (age <= 90) return 'online';
  if (age <= 210) return 'syncing';
  return 'offline';
}

function isClockOnline() {
  const st = getClockStatus();
  return st === 'online' || st === 'syncing';
}

function setOptimistic(patch) {
  store.optimistic = {
    cmdAt: Date.now(),
    until: Date.now() + (patch.mode === 'stopping' ? 5000 : 12000),
    ...patch
  };
  renderState();
}

function getActiveOptimistic() {
  if (!store.optimistic) return null;
  if (Date.now() > store.optimistic.until) {
    store.optimistic = null;
    return null;
  }
  return store.optimistic;
}

function cleanLibraryReciter(raw) {
  const s = String(raw || '').trim();
  if (!s) return '';
  const low = s.toLowerCase();
  if (['my mp3 library', 'my library', 'uploaded mp3', 'supabase'].includes(low)) return '';
  return s;
}

function formatLibrarySubtitle(reciter) {
  const clean = cleanLibraryReciter(reciter);
  return clean ? `${clean} • Supabase` : 'Uploaded MP3 • Supabase';
}

function cleanDisplaySubtitle(sub) {
  const s = String(sub || '').trim();
  if (!s) return 'Quran Radio Live';
  const low = s.toLowerCase();
  if (['my mp3 library • my library', 'my library • cloud mp3', 'my library • my library'].includes(low)) {
    return t('uploadedMp3');
  }
  if (low.endsWith('• my library')) {
    const prefix = cleanLibraryReciter(s.replace(/\s*•\s*my library$/i, ''));
    return prefix || t('uploadedMp3');
  }
  return s;
}

function findMatchingLibraryTrack(title, sub = '') {
  if (!store.mp3Library.length || !title) return null;
  const tNorm = String(title).trim().toLowerCase();
  const byTitle = store.mp3Library.find((x) => String(x.title || '').trim().toLowerCase() === tNorm);
  if (byTitle) return byTitle;
  const sLow = String(sub || '').toLowerCase();
  if (sLow.includes('supabase') || sLow.includes('my library') || sLow.includes('uploaded mp3')) {
    return store.mp3Library.find((x) => tNorm.includes(String(x.title || '').trim().toLowerCase())) || null;
  }
  return null;
}

function isLibraryTrackPlaying(item) {
  if (!item) return false;
  const online = isClockOnline();
  const opt = getActiveOptimistic();
  if (opt) {
    if (opt.mode === 'stopping') return false;
    return !!(opt.isLib && String(opt.title || '').trim().toLowerCase() === String(item.title || '').trim().toLowerCase());
  }
  if (!online || (!store.deviceState.isPlaying && !store.deviceState.buffering)) return false;
  return String(store.deviceState.currentStationName || '').trim().toLowerCase() === String(item.title || '').trim().toLowerCase();
}

// ==================== CLOUD ACTIONS ====================
async function sendControl(payload) {
  const defaults = {
    stationIdx: store.deviceState.currentStationIdx ?? 0,
    volume: store.config.volume ?? 65,
    volumeBoost: store.config.volumeBoost ?? 1
  };
  try {
    if (mqttBridge.isConnected()) {
      await mqttBridge.publishControl(payload, defaults);
      return;
    }
    await writeControlCommand(payload, defaults);
  } catch (e) {
    // Graceful fallback to Firebase RTDB if MQTT publish fails
    if (mqttBridge.isConnected()) {
      try {
        await writeControlCommand(payload, defaults);
        return;
      } catch (e2) {
        toast('Cloud error: ' + (e2?.message || 'failed'));
        return;
      }
    }
    toast('Cloud error: ' + (e?.message || 'failed'));
  }
}

async function saveConfigToCloud(partial) {
  store.config = { ...store.config, ...partial, updatedAt: Date.now() };
  try {
    await writeConfig(store.config);
  } catch (e) {
    toast('Save failed: ' + (e?.message || 'error'));
  }
}

// ==================== PRAYER TIMES WITH CALIBRATION ====================
function getActiveOffsets() {
  if (Array.isArray(store.config.prayerOffsets) && store.config.prayerOffsets.length === 5) {
    return normalizeOffsets(store.config.prayerOffsets);
  }
  return loadLocalOffsets();
}

function getEffectivePrayers(nowDate = new Date()) {
  const online = isClockOnline();
  let base = null;
  if (online && Array.isArray(store.deviceState.prayers) && store.deviceState.prayers.length === 5) {
    const parsed = store.deviceState.prayers.map((p, idx) => ({
      key: PRAYER_KEYS[idx] || p.name,
      name: p.name,
      time: p.time,
      minutes: parseHHMMToMin(p.time)
    }));
    if (parsed.every((p) => p.minutes >= 0)) base = parsed;
  }
  if (!base) {
    const lat = Number(store.config.latitude ?? 36.8065);
    const lng = Number(store.config.longitude ?? 10.1815);
    const tz = Number(store.config.tzOffset ?? 1);
    const method = store.config.calcMethod || 'TUNISIA';
    base = computePrayerTimesLocal(nowDate, lat, lng, tz, method);
  }
  return applyOffsetsToPrayers(base, getActiveOffsets());
}

// ==================== NAVIGATION ====================
function switchTab(tab) {
  store.activeTab = tab;
  document.querySelectorAll('.page').forEach((p) => p.classList.remove('active'));
  document.querySelectorAll('.nav-btn').forEach((b) => {
    b.classList.toggle('active', b.dataset.tab === tab);
  });
  const target = $(`tab-${tab}`);
  if (target) target.classList.add('active');
  window.scrollTo({ top: 0, behavior: 'smooth' });
}

function switchAudioSeg(seg) {
  store.audioSeg = seg;
  document.querySelectorAll('#audio-seg .seg-btn').forEach((b) => {
    b.classList.toggle('active', b.dataset.seg === seg);
  });
  document.querySelectorAll('#tab-audio .seg-panel').forEach((p) => p.classList.remove('active'));
  const target = $(`audio-panel-${seg}`);
  if (target) target.classList.add('active');
}

function jumpToTelemetry() {
  switchTab('settings');
  setTimeout(() => $('telemetry-card')?.scrollIntoView({ behavior: 'smooth', block: 'center' }), 140);
}

// ==================== PLAYBACK ACTIONS ====================
function playStationQuick(idx) {
  const list = store.config.stations || [];
  const st = list[idx] || list[0];
  if (!st) return;
  setOptimistic({
    mode: 'connecting',
    stationIdx: idx,
    title: st.name,
    subtitle: st.subtitle || 'Quran Radio Live',
    isCustom: false,
    isYt: false
  });
  toast(`${t('connecting')} ${st.name}`);
  sendControl({ action: 'play', stationIdx: idx });
}

function playCustomRadioStream(name, url) {
  if (!url) return;
  setOptimistic({
    mode: 'connecting',
    title: name,
    subtitle: 'MP3Quran Live Radio',
    isCustom: true,
    isYt: false
  });
  toast(`${t('connecting')} ${name}`);
  sendControl({
    action: 'play',
    customUrl: url,
    customTitle: name,
    customSubtitle: 'MP3Quran Live Radio'
  });
}

function playSurahDirect(reciterObj, surahNum) {
  const rec = reciterObj || getSelectedReciter();
  const sObj = SURAHS[surahNum - 1];
  if (!sObj || !rec) return;
  const server = normalizeServerUrl(rec.server);
  const url = `${server}${sObj.pad}.mp3`;
  const title = `Surah ${sObj.en} (${sObj.pad})`;
  const subtitle = `${rec.name}${rec.rewaya && rec.rewaya !== 'Hafs' ? ` (${rec.rewaya})` : ''} • MP3Quran`;
  setOptimistic({
    mode: 'connecting',
    title,
    subtitle,
    isCustom: true,
    isYt: false
  });
  toast(`${t('connecting')} ${t('surahWord')} ${tSurahName(sObj)}`);
  sendControl({
    action: 'play',
    customUrl: url,
    customTitle: title,
    customSubtitle: subtitle
  });
}

function playLibraryTrack(item) {
  if (!item || !item.url) return;
  const sub = formatLibrarySubtitle(item.reciter);
  const dur = Number(item.durationSec || 0);
  setOptimistic({
    mode: 'connecting',
    title: item.title || 'Library MP3',
    subtitle: sub,
    durationSec: dur,
    isCustom: true,
    isYt: false,
    isLib: true
  });
  toast(`${t('connecting')} ${item.title.slice(0, 28)}`);
  sendControl({
    action: 'play',
    customUrl: item.url,
    customTitle: item.title || 'Library MP3',
    customSubtitle: sub,
    durationSec: dur
  });
}

function toggleLibraryTrack(item) {
  if (!item) return;
  if (isLibraryTrackPlaying(item)) {
    const keepSec = Math.max(0, Math.floor(store.localElapsedSec || Number(store.deviceState.elapsedSec || 0)));
    const keepDur = Math.max(0, Math.floor(store.localDurationSec || Number(item.durationSec || 0)));
    setOptimistic({ mode: 'stopping', isPaused: true, elapsedSec: keepSec, durationSec: keepDur, title: item.title });
    toast(t('pausing'));
    sendControl({ action: 'pause' });
  } else {
    playLibraryTrack(item);
  }
}

function playAllLibrary() {
  if (!store.mp3Library.length) {
    toast(t('noTracksYet'));
    return;
  }
  if ((store.config.autoNextMode || 'next') !== 'next') {
    saveConfigToCloud({ autoNextMode: 'next' });
    renderAutoNextBtn();
  }
  playLibraryTrack(store.mp3Library[0]);
}

// ==================== SLEEP TIMER ====================
function setSleepTimer(option) {
  if (option === '0' || option === 0 || option === 'off') {
    store.sleep = { mode: 'off', endAt: 0, startTitle: '' };
    toast(t('sleepCancelledToast'));
  } else if (option === 'end') {
    const curTitle = store.deviceState.currentStationName || '';
    store.sleep = { mode: 'end', endAt: 0, startTitle: curTitle };
    toast(`${t('sleepActiveToast')}: ${t('sleepEndTrack')}`);
  } else {
    const mins = parseInt(option, 10);
    if (mins > 0) {
      store.sleep = { mode: 'minutes', endAt: Date.now() + mins * 60 * 1000, startTitle: '' };
      toast(`${t('sleepActiveToast')}: ${mins} min`);
    }
  }
  renderSleepUI();
  $('sleep-modal')?.classList.remove('open');
}

function renderSleepUI() {
  const btn = $('btn-sleep');
  const lbl = $('sleep-lbl');
  if (!btn || !lbl) return;

  if (store.sleep.mode === 'minutes') {
    const remSec = Math.max(0, Math.ceil((store.sleep.endAt - Date.now()) / 1000));
    btn.classList.add('active');
    lbl.textContent = fmtMS(remSec);
  } else if (store.sleep.mode === 'end') {
    btn.classList.add('active');
    lbl.textContent = t('sleepEndTrack');
  } else {
    btn.classList.remove('active');
    lbl.textContent = t('sleepTimer');
  }

  document.querySelectorAll('#sleep-options .sleep-opt').forEach((opt) => {
    const val = opt.dataset.sleep;
    const isAct =
      (store.sleep.mode === 'off' && val === '0') ||
      (store.sleep.mode === 'end' && val === 'end');
    opt.classList.toggle('active', isAct);
  });
}

function tickSleepTimer() {
  if (store.sleep.mode === 'off') return;
  if (store.sleep.mode === 'minutes') {
    if (Date.now() >= store.sleep.endAt) {
      store.sleep = { mode: 'off', endAt: 0, startTitle: '' };
      setOptimistic({ mode: 'stopping' });
      sendControl({ action: 'stop' });
      toast(t('sleepStoppedToast'));
    }
    renderSleepUI();
    return;
  }
  if (store.sleep.mode === 'end') {
    const s = store.deviceState;
    const online = isClockOnline();
    const curTitle = s.currentStationName || '';
    const reachedEnd = !store.localIsLive && store.localDurationSec > 5 && store.localElapsedSec >= store.localDurationSec - 1;
    const trackChanged = store.sleep.startTitle && curTitle && curTitle !== store.sleep.startTitle;
    if (online && (reachedEnd || trackChanged)) {
      store.sleep = { mode: 'off', endAt: 0, startTitle: '' };
      setOptimistic({ mode: 'stopping' });
      sendControl({ action: 'stop' });
      toast(t('sleepStoppedToast'));
      renderSleepUI();
    } else if (online && !s.isPlaying && !s.buffering && !getActiveOptimistic()) {
      store.sleep = { mode: 'off', endAt: 0, startTitle: '' };
      renderSleepUI();
    }
  }
}

// ==================== FAVORITES ====================
function toggleFavorite(kind, id) {
  const list = store.favorites[kind];
  if (!list) return;
  const idx = list.indexOf(id);
  if (idx >= 0) {
    list.splice(idx, 1);
    toast(t('toastFavRemoved'));
  } else {
    list.unshift(id);
    toast(t('toastFavAdded'));
  }
  saveFavorites();
  renderSurahs();
  renderStations();
  renderLibrary();
  renderHomeShelf();
}

// ==================== STATUS, HERO & NOW PLAYING ====================
function updateStatusIndicators() {
  const status = getClockStatus();
  const hasLastSeen = Number(store.deviceState.lastSeen || 0) > 0;
  let dotClass = 'dot warn';
  let label = t('statusWaiting');
  let pillClass = 'badge-pill warn';

  if (status === 'online') {
    dotClass = 'dot';
    label = t('statusOnline');
    pillClass = 'badge-pill ok';
  } else if (status === 'syncing') {
    dotClass = 'dot warn';
    label = t('statusSyncing');
    pillClass = 'badge-pill warn';
  } else if (hasLastSeen) {
    dotClass = 'dot err';
    label = t('statusOffline');
    pillClass = 'badge-pill err';
  }

  ['online-dot', 'sb-online-dot'].forEach((id) => { if ($(id)) $(id).className = dotClass; });
  ['online-text', 'sb-online-text'].forEach((id) => { if ($(id)) $(id).textContent = label; });
  const tPill = $('t-status-pill');
  if (tPill) { tPill.className = pillClass; tPill.textContent = label; }

  if (store.lastOnlineStatus !== null && store.lastOnlineStatus !== status) {
    store.lastOnlineStatus = status;
    renderState();
    return;
  }
  store.lastOnlineStatus = status;
}

function renderPrayerHero(nowDate = new Date()) {
  const online = isClockOnline();
  const prayers = getEffectivePrayers(nowDate);
  const next = computeNextPrayerFromList(prayers, nowDate);

  $('next-prayer-name').textContent = tPrayer(next.nextKey);
  $('countdown').textContent = fmtHMS(next.countdownSec);

  const pill = $('adhan-live-pill');
  if (online && store.deviceState.adhanPlaying) {
    const pName = tPrayer(store.deviceState.adhanPrayer || '');
    pill.textContent = `${t('adhanPlaying')}${pName ? ' • ' + pName : ''}`;
    pill.className = 'adhan-live-pill show playing';
  } else if (online && store.deviceState.adhanPaused) {
    const pName = tPrayer(store.deviceState.adhanPausePrayer || '');
    pill.textContent = `${t('adhanPaused')}${pName ? ' • ' + pName : ''}`;
    pill.className = 'adhan-live-pill show';
  } else {
    pill.className = 'adhan-live-pill';
  }

  const rowKey = `${getLang()}|${next.nextIdx}|` + prayers.map((p) => p.time).join(',');
  if (rowKey !== store.lastPrayerRowKey) {
    store.lastPrayerRowKey = rowKey;
    $('prayer-strip').innerHTML = prayers.map((p, i) => `
      <div class="prayer-pill ${i === next.nextIdx ? 'active' : ''}">
        <div class="p-name">${escHtml(tPrayer(p.key))}</div>
        <div class="p-time tabular">${escHtml(p.time)}</div>
      </div>
    `).join('');
  }
}

function renderTimelineUI(isPlayingNow) {
  const seekRow = $('timeline-seek');
  const liveRow = $('timeline-live');
  const liveBadge = $('live-badge');
  const seekEl = $('seek-slider');
  const elSpan = $('tl-elapsed');
  const durSpan = $('tl-duration');
  const liveTimer = $('tl-live-timer');

  const rewBtn = $('btn-rew-15');
  const fwdBtn = $('btn-fwd-15');
  if (!store.localIsLive && store.localDurationSec > 0) {
    seekRow.classList.add('show');
    liveRow.classList.remove('show');
    if (rewBtn) rewBtn.classList.remove('hidden');
    if (fwdBtn) fwdBtn.classList.remove('hidden');
    const clamped = Math.max(0, Math.min(store.localDurationSec, Math.floor(store.localElapsedSec)));
    const pct = Math.min(100, Math.max(0, (clamped / store.localDurationSec) * 100));
    if (!store.seekDragging) {
      seekEl.max = String(store.localDurationSec);
      seekEl.value = String(clamped);
      seekEl.style.setProperty('--pct', `${pct.toFixed(1)}%`);
      elSpan.textContent = fmtMS(clamped);
    }
    durSpan.textContent = fmtMS(store.localDurationSec);
  } else {
    seekRow.classList.remove('show');
    liveRow.classList.add('show');
    if (rewBtn) rewBtn.classList.add('hidden');
    if (fwdBtn) fwdBtn.classList.add('hidden');
    liveBadge.classList.toggle('idle', !isPlayingNow);
    liveTimer.textContent = isPlayingNow ? fmtHMS(store.localElapsedSec) : '00:00:00';
  }
}

function renderAutoNextBtn() {
  const btn = $('btn-autonext');
  const lbl = $('autonext-lbl');
  if (!btn || !lbl) return;
  const mode = store.config.autoNextMode || store.deviceState.autoNextMode || 'next';
  btn.classList.remove('active', 'emerald');
  if (mode === 'repeat') {
    btn.classList.add('emerald');
    lbl.textContent = t('repeatOne');
  } else if (mode === 'off') {
    lbl.textContent = t('autoOff');
  } else {
    btn.classList.add('active');
    lbl.textContent = t('autoNext');
  }
}

function renderTelemetry(s, online) {
  $('t-fw').textContent = s.firmwareVersion || '--';
  const authEl = $('t-auth');
  const mqttBadge = store.mqttStatus === 'connected'
    ? ' • MQTT ✓'
    : (store.mqttStatus === 'error' ? ` • MQTT err${store.mqttError ? ':' + store.mqttError : ''}` : '');
  if (s.authMode === 'token') {
    authEl.textContent = `Token ✓${mqttBadge}`;
    authEl.style.color = 'var(--emerald-ink)';
  } else if (store.mqttStatus === 'connected') {
    authEl.textContent = 'MQTT ✓';
    authEl.style.color = 'var(--emerald-ink)';
  } else if (s.authMode === 'open') {
    authEl.textContent = s.authError ? `Open (${s.authError})` : 'Open';
    authEl.style.color = 'var(--warn-ink)';
  } else if (store.mqttStatus === 'connecting') {
    authEl.textContent = 'MQTT...';
    authEl.style.color = 'var(--warn-ink)';
  } else {
    authEl.textContent = '--';
    authEl.style.color = '';
  }
  $('t-reset').textContent = s.resetReason || '--';
  $('t-rssi').textContent = (online && s.rssi) ? `${s.rssi} dBm` : '--';
  $('t-heap').textContent = (online && s.freeHeap) ? `${(s.freeHeap / 1024).toFixed(1)} KB` : '--';
  $('t-buf').textContent = (online && s.bufferPct !== undefined) ? `${s.bufferPct}%` : '--';
  $('t-timesync').textContent = (s.timeSynced === true) ? 'NTP ✓' : (s.timeSynced === false ? 'Pending' : '--');
  $('t-localtime').textContent = s.localTime || '--';
  $('t-ip').textContent = s.ipAddress || '--';

  const lanLink = $('lan-ip-link');
  if (lanLink && s.ipAddress) {
    lanLink.href = `http://${s.ipAddress}`;
    lanLink.textContent = `${t('openLocalUi')} (${s.ipAddress})`;
  }

  const otaSt = String(s.otaStatus || 'idle');
  const otaPill = $('ota-status-pill');
  if (otaPill) {
    otaPill.title = otaSt;
    if (!online) {
      otaPill.className = 'badge-pill';
      otaPill.textContent = ['preparing', 'downloading', 'flashed_rebooting'].includes(otaSt)
        ? `${t('statusOffline')} (stale)`
        : t('statusOffline');
    } else if (otaSt.startsWith('error')) {
      otaPill.className = 'badge-pill err';
      otaPill.textContent = 'Error';
    } else if (['preparing', 'downloading', 'flashed_rebooting'].includes(otaSt)) {
      otaPill.className = 'badge-pill warn';
      otaPill.textContent = otaSt === 'flashed_rebooting' ? 'Rebooting...' : `${otaSt}...`;
    } else {
      otaPill.className = 'badge-pill ok';
      otaPill.textContent = s.firmwareVersion || t('otaIdle');
    }
  }
  updateCloudOtaTracker(s, online);
}

function renderState() {
  updateStatusIndicators();
  const s = store.deviceState;
  const online = isClockOnline();
  const opt = getActiveOptimistic();

  const activeCityId = (online && s.city) ? s.city : (store.config.city || s.city || 'Tunis');
  $('city-label').textContent = tCity(activeCityId);
  renderPrayerHero(new Date());

  const npCard = $('np-card');
  npCard.classList.toggle('offline-state', !online && !opt);

  const curIdx = (opt && typeof opt.stationIdx === 'number') ? opt.stationIdx : (s.currentStationIdx ?? 0);
  const stObj = (store.config.stations || [])[curIdx] || {};

  let title = s.currentStationName || stObj.name || 'Yasser Al-Dosari';
  let rawSub = s.currentStationSubtitle || stObj.subtitle || 'Quran Radio Live';
  let sub = cleanDisplaySubtitle(rawSub);
  let isPlayingUI = online && !!s.isPlaying;
  let isBufferingUI = online && !!s.buffering;

  if (opt) {
    if (opt.title) title = opt.title;
    if (opt.subtitle) { rawSub = opt.subtitle; sub = cleanDisplaySubtitle(opt.subtitle); }
    if (opt.mode === 'connecting') {
      isPlayingUI = false;
      isBufferingUI = true;
      sub = t('connecting');
    } else if (opt.mode === 'stopping') {
      isPlayingUI = false;
      isBufferingUI = false;
      sub = t('stopping');
    }
  } else if (online && s.buffering) {
    sub = t('buffering');
  }

  $('np-title').textContent = title;
  $('np-sub').textContent = sub;

  const matchedLib = findMatchingLibraryTrack(title, rawSub);
  const renBtn = $('np-rename-btn');
  if (matchedLib) {
    renBtn.classList.remove('hidden');
    renBtn.dataset.libId = matchedLib.id;
  } else {
    renBtn.classList.add('hidden');
    renBtn.dataset.libId = '';
  }

  const isAdhanPlayingNow = online && !!s.adhanPlaying && !opt;
  const isPausedNow = online && !!s.isPaused && !s.isPlaying && !s.buffering && !opt;
  let eyebrow = t('readyIdle');
  if (opt && opt.mode === 'connecting') eyebrow = t('connecting');
  else if (opt && opt.mode === 'stopping') eyebrow = opt.isPaused ? t('pausing') : t('stopping');
  else if (!online) eyebrow = t('clockOfflineState');
  else if (isAdhanPlayingNow) eyebrow = `${t('adhanPlaying')} • ${tPrayer(s.adhanPrayer || '')}`;
  else if (s.isPlaying) eyebrow = t('nowPlaying');
  else if (s.buffering) eyebrow = t('buffering');
  else if (isPausedNow) eyebrow = t('pausedState');
  $('np-eyebrow').textContent = eyebrow;

  $('waveform').classList.toggle('playing', isPlayingUI);
  $('play-btn').classList.toggle('buffering', isBufferingUI);
  $('play-icon').innerHTML = (isPlayingUI || isBufferingUI)
    ? '<path d="M6 5h4v14H6zm8 0h4v14h-4z"/>'
    : '<path d="M8 5v14l11-7z"/>';

  const serverDur = Number(s.durationSec || 0);
  const serverElapsed = Number(s.elapsedSec || 0);
  const serverLive = (s.isLive !== undefined) ? !!s.isLive : (serverDur <= 0);
  const hasFiniteServer = (!serverLive && serverDur > 0);

  if (opt && opt.mode === 'connecting') {
    store.localIsLive = !(Number(opt.durationSec || 0) > 0);
    store.localDurationSec = Number(opt.durationSec || 0);
    if (typeof opt.elapsedSec === 'number' && opt.elapsedSec > 0) {
      store.localElapsedSec = opt.elapsedSec;
    } else if (!opt.isResume) {
      store.localElapsedSec = 0;
    }
  } else if (opt && opt.mode === 'stopping' && opt.isPaused && (Number(opt.durationSec || 0) > 0 || hasFiniteServer)) {
    // Keep exact frozen MM:SS timeline while transitioning to paused (never snap to 00:00!)
    const dur = Number(opt.durationSec || serverDur || 0);
    store.localIsLive = false;
    store.localDurationSec = dur;
    if (typeof opt.elapsedSec === 'number') {
      store.localElapsedSec = Math.min(dur, Math.max(0, opt.elapsedSec));
    }
  } else if (online) {
    store.localIsLive = !hasFiniteServer;
    store.localDurationSec = hasFiniteServer ? serverDur : 0;
    if (!store.seekDragging && (Date.now() - store.lastSeekSentMs > 2500)) {
      if (isPlayingUI) {
        const drift = Math.min(210, Math.max(0, getClockAgeSec()));
        store.localElapsedSec = hasFiniteServer
          ? Math.min(serverDur, serverElapsed + drift)
          : (serverElapsed + drift);
      } else if (isPausedNow && hasFiniteServer) {
        store.localElapsedSec = Math.min(serverDur, Math.max(0, serverElapsed));
      } else {
        store.localElapsedSec = 0;
      }
    }
  } else if (hasFiniteServer) {
    store.localIsLive = false;
    store.localDurationSec = serverDur;
    store.localElapsedSec = Math.min(serverDur, Math.max(0, serverElapsed));
  } else {
    store.localIsLive = true;
    store.localDurationSec = 0;
    store.localElapsedSec = 0;
  }
  renderTimelineUI(isPlayingUI);

  if (!store.volDragging && Date.now() >= (store.volLockUntilMs || 0)) {
    const v = (online ? s.volume : null) ?? store.config.volume ?? s.volume ?? 65;
    const vs = $('vol-slider');
    if (vs && vs.value !== String(v)) {
      vs.value = String(v);
      updateRangeUI(vs);
      $('vol-val').textContent = `${v}%`;
    }
  }

  renderTelemetry(s, online);
  renderAutoNextBtn();
  renderSleepUI();
  renderHomeShelf();
  renderStations();
}

// ==================== HOME SHELF (ARTWORK + EDIT + CLEAR DELETE) ====================
function renderHomeShelf() {
  const wrap = $('home-shelf-grid');
  if (!wrap) return;

  const cards = [];
  const activeRec = getSelectedReciter();

  // 1. Starred Surahs (up to 2)
  store.favorites.surahs.slice(0, 2).forEach((num) => {
    const s = SURAHS[num - 1];
    if (!s) return;
    cards.push({
      kind: 'surah',
      id: String(num),
      title: `${t('surahWord')} ${tSurahName(s)}`,
      meta: `${s.pad} • ${tReciter(activeRec)}`,
      cat: 'quran',
      playing: false,
      isLibrary: false
    });
  });

  // 2. Starred Radios (up to 2)
  const stations = store.config.stations || [];
  store.favorites.stations.slice(0, 2).forEach((url) => {
    const idx = stations.findIndex((st) => st.url === url);
    if (idx < 0) return;
    const st = stations[idx];
    const online = isClockOnline();
    const isPlaying = online && store.deviceState.isPlaying && !store.deviceState.isCustomStream && store.deviceState.currentStationIdx === idx;
    cards.push({
      kind: 'station',
      id: String(idx),
      title: st.name,
      meta: t('favoriteStation'),
      cat: 'adhkar',
      playing: isPlaying,
      isLibrary: false
    });
  });

  // 3. My MP3 Library (pinned favorites first, with rich artwork + Edit + Clear Delete!)
  const sortedLib = [...store.mp3Library].sort((a, b) => {
    const af = store.favorites.library.includes(a.id) ? 1 : 0;
    const bf = store.favorites.library.includes(b.id) ? 1 : 0;
    return bf - af;
  });
  sortedLib.slice(0, Math.max(4, 6 - cards.length)).forEach((item) => {
    const rec = cleanLibraryReciter(item.reciter) || t('uploadedMp3');
    const dur = item.durationSec ? fmtMS(item.durationSec) : '--:--';
    cards.push({
      kind: 'library',
      id: item.id,
      title: item.title,
      meta: `${rec} • ${dur}`,
      cat: inferLibraryCategory(item),
      playing: isLibraryTrackPlaying(item),
      isLibrary: true
    });
  });

  if (!cards.length) {
    wrap.innerHTML = `
      <div class="empty-cta" id="home-empty-cta">
        <svg width="26" height="26" viewBox="0 0 24 24" fill="none" stroke="var(--accent)" stroke-width="1.8"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="17 8 12 3 7 8"/><line x1="12" y1="3" x2="12" y2="15"/></svg>
        <div class="empty-cta-title">${escHtml(t('emptyShelfTitle'))}</div>
        <div class="empty-cta-sub">${escHtml(t('emptyShelfSub'))}</div>
      </div>`;
    $('home-empty-cta').onclick = openUploadMp3Modal;
    return;
  }

  wrap.innerHTML = `<div class="shelf-grid">${cards.slice(0, 6).map((c) => {
    const overlayInner = c.playing
      ? '<span class="eq-bars"><span></span><span></span><span></span></span>'
      : '<svg width="16" height="16" viewBox="0 0 24 24" fill="currentColor" style="margin-inline-start:2px"><path d="M8 5v14l11-7z"/></svg>';

    const artHtml = c.isLibrary
      ? `<div class="lib-art-box sm">${renderCategoryCoverSvg(c.cat)}<div class="lib-art-play-overlay">${overlayInner}</div></div>`
      : `<button type="button" class="shelf-play" aria-label="${escHtml(t('playBtn'))}">${overlayInner}</button>`;

    const actionsHtml = c.isLibrary
      ? `<div class="row-actions">
           <button type="button" class="icon-btn" data-shelf-rename="${escHtml(c.id)}" title="${escHtml(t('renameBtn'))}" aria-label="${escHtml(t('renameBtn'))}">${EDIT_SVG}</button>
           <button type="button" class="icon-btn del-visible" data-shelf-del="${escHtml(c.id)}" title="${escHtml(t('deleteBtn'))}" aria-label="${escHtml(t('deleteBtn'))}">${TRASH_SVG}</button>
         </div>`
      : '';

    return `
      <div class="shelf-item ${c.playing ? 'playing' : ''}" data-shelf-kind="${c.kind}" data-shelf-id="${escHtml(c.id)}">
        ${artHtml}
        <div class="shelf-info">
          <div class="shelf-name">${escHtml(c.title)}</div>
          <div class="shelf-meta">${c.isLibrary ? `<span class="lib-cat-pill">${escHtml(tCategory(c.cat))}</span>` : ''}${escHtml(c.meta)}</div>
        </div>
        ${actionsHtml}
      </div>`;
  }).join('')}</div>`;

  wrap.querySelectorAll('.shelf-item').forEach((el) => {
    el.onclick = (ev) => {
      if (ev.target.closest('[data-shelf-rename]') || ev.target.closest('[data-shelf-del]')) return;
      const { shelfKind, shelfId } = el.dataset;
      if (shelfKind === 'surah') playSurahDirect(getSelectedReciter(), Number(shelfId));
      else if (shelfKind === 'station') playStationQuick(Number(shelfId));
      else if (shelfKind === 'library') {
        const item = store.mp3Library.find((x) => x.id === shelfId);
        if (item) toggleLibraryTrack(item);
      }
    };
  });

  wrap.querySelectorAll('[data-shelf-rename]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      const item = store.mp3Library.find((x) => x.id === btn.dataset.shelfRename);
      if (item) openRenameModal(item);
    };
  });

  wrap.querySelectorAll('[data-shelf-del]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      const item = store.mp3Library.find((x) => x.id === btn.dataset.shelfDel);
      if (item) openDeleteLibraryModal(item);
    };
  });
}

// ==================== TAB 2: RECITER PICKER + 114 SURAHS ====================
function renderReciterHeader() {
  const rec = getSelectedReciter();
  if (!rec) return;
  $('active-reciter-name').textContent = tReciter(rec);
  $('active-reciter-meta').textContent = `${tRewaya(rec)} • ${rec.surahTotal || 114} ${t('surahsCount')}`;
  const pill = $('reciter-count-pill');
  if (pill) pill.textContent = `${store.reciters.length}+ ${t('reciterLabel')}`;
}

function renderReciterQuickChips() {
  const wrap = $('reciter-quick-chips');
  if (!wrap) return;
  const featured = CURATED_RECITERS.slice(0, 12);
  wrap.innerHTML = featured.map((r) => {
    const active = r.key === store.selectedReciterKey;
    const tag = r.rewaya !== 'Hafs' ? ` (${tRewaya(r)})` : '';
    return `<button type="button" class="chip ${active ? 'active' : ''}" data-pick-rec="${escHtml(r.key)}">${escHtml(tReciter(r))}${escHtml(tag)}</button>`;
  }).join('');
  wrap.querySelectorAll('[data-pick-rec]').forEach((b) => {
    b.onclick = () => selectReciterByKey(b.dataset.pickRec);
  });
}

function renderReciterModalList(filterText = '') {
  const wrap = $('reciter-modal-list');
  if (!wrap) return;
  const q = filterText.trim().toLowerCase();

  const matches = store.reciters.filter((r) => {
    if (!q) return true;
    return (
      r.name.toLowerCase().includes(q) ||
      (r.ar && r.ar.includes(filterText.trim())) ||
      (r.rewaya && r.rewaya.toLowerCase().includes(q)) ||
      (r.rewayaAr && r.rewayaAr.includes(filterText.trim()))
    );
  });

  if (!matches.length) {
    wrap.innerHTML = `<div style="text-align:center;color:var(--muted);font-size:13px;padding:20px">--</div>`;
    return;
  }

  const pinned = matches.filter((r) => r.pinned);
  const complete = matches.filter((r) => !r.pinned && (r.surahTotal || 114) >= 114);
  const partial = matches.filter((r) => !r.pinned && (r.surahTotal || 114) < 114);

  const rowHtml = (r) => {
    const isAct = r.key === store.selectedReciterKey;
    const rew = tRewaya(r);
    const isMaghreb = r.rewaya === 'Qaloon' || r.rewaya === 'Warsh';
    return `
      <div class="audio-row ${isAct ? 'active' : ''}" data-modal-rec="${escHtml(r.key)}">
        <div class="audio-row-main">
          <div style="min-width:0">
            <div class="row-title">${escHtml(tReciter(r))}</div>
            <div class="row-sub">${getLang() === 'ar' ? escHtml(r.name) : escHtml(r.ar)} &bull; ${r.surahTotal || 114} ${escHtml(t('surahsCount'))}</div>
          </div>
        </div>
        <span class="riwaya-tag ${isMaghreb ? 'qaloon' : ''}">${escHtml(rew)}</span>
      </div>`;
  };

  let html = '';
  if (pinned.length) {
    html += `<div class="section-label">★ ${escHtml(t('pinnedReciters'))}</div>`;
    html += pinned.map(rowHtml).join('');
  }
  if (complete.length) {
    html += `<div class="section-label">${escHtml(t('allReciters'))} (${complete.length})</div>`;
    html += complete.slice(0, q ? 120 : 80).map(rowHtml).join('');
  }
  if (partial.length) {
    html += `<div class="section-label">${escHtml(t('partialReciters'))} (${partial.length})</div>`;
    html += partial.slice(0, 40).map(rowHtml).join('');
  }
  wrap.innerHTML = html;

  wrap.querySelectorAll('[data-modal-rec]').forEach((el) => {
    el.onclick = () => {
      selectReciterByKey(el.dataset.modalRec);
      $('reciter-modal').classList.remove('open');
    };
  });
}

function renderSurahs() {
  const wrap = $('surah-list');
  const chipsWrap = $('surah-popular-chips');
  if (!wrap) return;

  const rec = getSelectedReciter();
  const allowedSet = Array.isArray(rec?.surahSet) ? new Set(rec.surahSet) : null;
  const availableSurahs = allowedSet ? SURAHS.filter((s) => allowedSet.has(s.num)) : SURAHS;

  if (chipsWrap) {
    const popList = POPULAR_SURAHS.filter((num) => !allowedSet || allowedSet.has(num));
    chipsWrap.innerHTML = popList.map((num) => {
      const s = SURAHS[num - 1];
      return `<button type="button" class="chip" data-pop-surah="${num}">${s.pad} ${escHtml(tSurahName(s))}</button>`;
    }).join('');
    chipsWrap.querySelectorAll('[data-pop-surah]').forEach((b) => {
      b.onclick = () => playSurahDirect(getSelectedReciter(), Number(b.dataset.popSurah));
    });
  }

  const q = ($('surah-search')?.value || '').trim().toLowerCase();
  const matches = availableSurahs.filter((s) => {
    if (!q) return true;
    return (
      s.en.toLowerCase().includes(q) ||
      s.fr.toLowerCase().includes(q) ||
      s.ar.includes(q) ||
      s.pad.includes(q) ||
      String(s.num) === q
    );
  });

  if (!matches.length) {
    wrap.innerHTML = `<div style="text-align:center;color:var(--muted);font-size:13px;padding:24px 8px">${escHtml(t('noMatchingSurah'))}</div>`;
    return;
  }

  const favMatches = matches.filter((s) => store.favorites.surahs.includes(s.num));
  const otherMatches = matches.filter((s) => !store.favorites.surahs.includes(s.num));

  const rowHtml = (s, isFav) => `
    <div class="audio-row" data-surah-play="${s.num}">
      <div class="audio-row-main">
        <div class="surah-num tabular">${s.pad}</div>
        <div style="min-width:0">
          <div class="row-title">${escHtml(t('surahWord'))} ${escHtml(tSurahName(s))}</div>
          <div class="row-sub">${getLang() === 'ar' ? escHtml(s.en) : escHtml(s.ar)} &bull; ${s.ayahs} ${escHtml(t('ayahsUnit'))}</div>
        </div>
      </div>
      <div class="row-actions">
        <button type="button" class="icon-btn ${isFav ? 'fav-active' : ''}" data-fav-surah="${s.num}" aria-label="Favorite">${starIcon(isFav)}</button>
      </div>
    </div>`;

  let html = '';
  if (favMatches.length) {
    html += `<div class="section-label">★ ${escHtml(t('favoritesPinned'))}</div>`;
    html += favMatches.map((s) => rowHtml(s, true)).join('');
    if (otherMatches.length) html += `<div class="section-label">${escHtml(t('allSurahs'))} (${availableSurahs.length})</div>`;
  }
  html += otherMatches.map((s) => rowHtml(s, false)).join('');
  wrap.innerHTML = html;

  wrap.querySelectorAll('[data-surah-play]').forEach((el) => {
    el.onclick = (ev) => {
      if (ev.target.closest('[data-fav-surah]')) return;
      playSurahDirect(getSelectedReciter(), Number(el.dataset.surahPlay));
    };
  });
  wrap.querySelectorAll('[data-fav-surah]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      toggleFavorite('surahs', Number(btn.dataset.favSurah));
    };
  });
}

// ==================== TAB 2: LIVE RADIOS & MP3QURAN RADIOS ====================
function renderStations() {
  const wrap = $('station-list');
  if (!wrap) return;
  const list = store.config.stations || [];
  const online = isClockOnline();
  const opt = getActiveOptimistic();
  const cur = (opt && !opt.isCustom && typeof opt.stationIdx === 'number')
    ? opt.stationIdx
    : (store.deviceState.currentStationIdx ?? 0);
  const customActive = opt ? !!opt.isCustom : !!store.deviceState.isCustomStream;

  wrap.innerHTML = list.map((st, i) => {
    const isAct = (!customActive && i === cur);
    const isFav = store.favorites.stations.includes(st.url);
    let badge = '';
    if (isAct && opt && opt.mode === 'connecting') {
      badge = `<span class="badge-pill warn">${escHtml(t('connectingTag'))}</span>`;
    } else if (isAct && online && store.deviceState.isPlaying) {
      badge = `<span class="badge-pill ok">${escHtml(t('playingTag'))}</span>`;
    }
    const delBtn = st.custom
      ? `<button type="button" class="icon-btn del-visible" data-del-st="${i}" aria-label="${escHtml(t('deleteBtn'))}">${TRASH_SVG}</button>`
      : '';
    return `
      <div class="audio-row ${isAct ? 'active' : ''}" data-play-st="${i}">
        <div class="audio-row-main">
          <div class="row-ico">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polygon points="11 5 6 9 2 9 2 15 6 15 11 19 11 5"/><path d="M15.54 8.46a5 5 0 0 1 0 7.07"/></svg>
          </div>
          <div style="min-width:0">
            <div class="row-title">${escHtml(st.name)}</div>
            <div class="row-sub">${escHtml(st.subtitle || st.url)}</div>
          </div>
        </div>
        <div class="row-actions">
          ${badge}
          <button type="button" class="icon-btn ${isFav ? 'fav-active' : ''}" data-fav-st="${escHtml(st.url)}" aria-label="Favorite">${starIcon(isFav)}</button>
          ${delBtn}
        </div>
      </div>`;
  }).join('');

  wrap.querySelectorAll('[data-play-st]').forEach((el) => {
    el.onclick = (ev) => {
      if (ev.target.closest('button')) return;
      playStationQuick(Number(el.dataset.playSt));
    };
  });
  wrap.querySelectorAll('[data-fav-st]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      toggleFavorite('stations', btn.dataset.favSt);
    };
  });
  wrap.querySelectorAll('[data-del-st]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      if (!confirm(t('confirmDeleteStation'))) return;
      const idx = Number(btn.dataset.delSt);
      saveConfigToCloud({ stations: list.filter((_, i) => i !== idx) });
      toast(t('toastStationRemoved'));
    };
  });
}

function renderApiRadios() {
  const wrap = $('api-radio-list');
  const cnt = $('api-radios-count');
  if (cnt) cnt.textContent = String(store.apiRadios.length || 0);
  if (!wrap) return;

  const q = ($('api-radio-search')?.value || '').trim().toLowerCase();
  const list = store.apiRadios.filter((r) => {
    if (!q) return true;
    return r.en.toLowerCase().includes(q) || r.ar.includes($('api-radio-search').value.trim());
  });

  if (!list.length) {
    wrap.innerHTML = `<div style="text-align:center;color:var(--muted);font-size:12.5px;padding:16px">--</div>`;
    return;
  }

  wrap.innerHTML = list.slice(0, 60).map((r) => {
    const label = getLang() === 'ar' ? r.ar : r.en;
    return `
      <div class="audio-row" data-api-rad-url="${escHtml(r.url)}" data-api-rad-name="${escHtml(label)}">
        <div class="audio-row-main">
          <div style="min-width:0">
            <div class="row-title">${escHtml(label)}</div>
            <div class="row-sub">${getLang() === 'ar' ? escHtml(r.en) : escHtml(r.ar)}</div>
          </div>
        </div>
        <div class="row-actions">
          <button type="button" class="btn-ghost sm" data-api-rad-save="${escHtml(r.url)}" data-api-rad-sname="${escHtml(label)}">+ ${escHtml(t('saveToMyStations'))}</button>
        </div>
      </div>`;
  }).join('');

  wrap.querySelectorAll('[data-api-rad-url]').forEach((el) => {
    el.onclick = (ev) => {
      if (ev.target.closest('[data-api-rad-save]')) return;
      playCustomRadioStream(el.dataset.apiRadName, el.dataset.apiRadUrl);
    };
  });
  wrap.querySelectorAll('[data-api-rad-save]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      const stations = [...(store.config.stations || [])];
      if (stations.length >= 16) { toast('Max 16 stations reached'); return; }
      if (stations.some((s) => s.url === btn.dataset.apiRadSave)) { toast(t('toastStationAdded')); return; }
      stations.push({ name: btn.dataset.apiRadSname, subtitle: 'MP3Quran Live Radio', url: btn.dataset.apiRadSave, custom: true });
      saveConfigToCloud({ stations });
      toast(t('toastStationAdded'));
    };
  });
}

// ==================== TAB 2: MY MP3 LIBRARY (ARTWORK + PREVIEW + DELETE) ====================
function renderLibraryCategoryFilters() {
  const wrap = $('lib-cat-filters');
  if (!wrap) return;
  const pills = [{ id: 'all', label: t('allCategories') }, ...LIBRARY_CATEGORIES.map((c) => ({ id: c.id, label: tCategory(c.id) }))];
  wrap.innerHTML = pills.map((p) => `
    <button type="button" class="chip ${store.libCategoryFilter === p.id ? 'active' : ''}" data-lib-filter="${p.id}">${escHtml(p.label)}</button>
  `).join('');
  wrap.querySelectorAll('[data-lib-filter]').forEach((btn) => {
    btn.onclick = () => {
      store.libCategoryFilter = btn.dataset.libFilter;
      renderLibraryCategoryFilters();
      renderLibrary();
    };
  });
}

function renderLibrary() {
  const wrap = $('library-list');
  const cntEl = $('lib-count');
  const qTxt = $('lib-quota-txt');
  const qFill = $('lib-quota-fill');

  const totalBytes = store.mp3Library.reduce((sum, x) => sum + Number(x.sizeBytes || 0), 0);
  const usedMB = totalBytes / 1048576;
  const pct = Math.min(100, (usedMB / SUPABASE_QUOTA_MB) * 100);
  if (cntEl) cntEl.textContent = String(store.mp3Library.length);
  if (qTxt) qTxt.textContent = `${usedMB.toFixed(1)} MB / ${SUPABASE_QUOTA_MB} MB`;
  if (qFill) qFill.style.width = `${pct.toFixed(1)}%`;

  renderHomeShelf();
  populateAdhanPresetDropdowns();

  if (!wrap) return;
  if (!store.mp3Library.length) {
    wrap.innerHTML = `<div style="text-align:center;color:var(--muted);font-size:12.5px;padding:22px 8px">${escHtml(t('noTracksYet'))}</div>`;
    return;
  }

  const filtered = store.libCategoryFilter === 'all'
    ? store.mp3Library
    : store.mp3Library.filter((item) => inferLibraryCategory(item) === store.libCategoryFilter);

  if (!filtered.length) {
    wrap.innerHTML = `<div style="text-align:center;color:var(--muted);font-size:12.5px;padding:22px 8px">${escHtml(t('noTracksInCategory'))}</div>`;
    return;
  }

  wrap.innerHTML = filtered.map((item) => {
    const mb = ((item.sizeBytes || 0) / 1048576).toFixed(1);
    const durTxt = item.durationSec ? fmtMS(item.durationSec) : '--:--';
    const recLabel = cleanLibraryReciter(item.reciter) || t('uploadedMp3');
    const isFav = store.favorites.library.includes(item.id);
    const active = isLibraryTrackPlaying(item);
    const cat = inferLibraryCategory(item);
    const previewOn = store.previewId === `lib:${item.id}`;
    const overlayInner = active
      ? '<span class="eq-bars"><span></span><span></span><span></span></span>'
      : '<svg width="16" height="16" viewBox="0 0 24 24" fill="currentColor" style="margin-inline-start:2px"><path d="M8 5v14l11-7z"/></svg>';

    return `
      <div class="audio-row ${active ? 'active' : ''}" data-lib-play="${escHtml(item.id)}">
        <div class="audio-row-main">
          <div class="lib-art-box">
            ${renderCategoryCoverSvg(cat)}
            <div class="lib-art-play-overlay">${overlayInner}</div>
          </div>
          <div style="min-width:0">
            <div class="row-title">${escHtml(item.title)}</div>
            <div class="row-sub tabular"><span class="lib-cat-pill">${escHtml(tCategory(cat))}</span>${escHtml(recLabel)} &bull; ${durTxt} &bull; ${mb} MB</div>
          </div>
        </div>
        <div class="row-actions">
          <button type="button" class="icon-btn ${previewOn ? 'preview-playing' : ''}" data-lib-preview="${escHtml(item.id)}" title="${escHtml(previewOn ? t('stopPreview') : t('previewLocal'))}" aria-label="${escHtml(t('previewLocal'))}">${previewOn ? STOP_SQ_SVG : HEADPHONE_SVG}</button>
          <button type="button" class="icon-btn ${isFav ? 'fav-active' : ''}" data-fav-lib="${escHtml(item.id)}" aria-label="Favorite">${starIcon(isFav)}</button>
          <button type="button" class="icon-btn" data-lib-rename="${escHtml(item.id)}" title="${escHtml(t('renameBtn'))}" aria-label="${escHtml(t('renameBtn'))}">${EDIT_SVG}</button>
          <button type="button" class="icon-btn del-visible" data-lib-del="${escHtml(item.id)}" title="${escHtml(t('deleteBtn'))}" aria-label="${escHtml(t('deleteBtn'))}">${TRASH_SVG}</button>
        </div>
      </div>`;
  }).join('');

  wrap.querySelectorAll('[data-lib-play]').forEach((el) => {
    el.onclick = (ev) => {
      if (ev.target.closest('button')) return;
      const item = store.mp3Library.find((x) => x.id === el.dataset.libPlay);
      if (item) toggleLibraryTrack(item);
    };
  });
  wrap.querySelectorAll('[data-lib-preview]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      const item = store.mp3Library.find((x) => x.id === btn.dataset.libPreview);
      if (item && item.url) toggleLocalPreview(`lib:${item.id}`, item.url);
    };
  });
  wrap.querySelectorAll('[data-fav-lib]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      toggleFavorite('library', btn.dataset.favLib);
    };
  });
  wrap.querySelectorAll('[data-lib-rename]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      const item = store.mp3Library.find((x) => x.id === btn.dataset.libRename);
      if (item) openRenameModal(item);
    };
  });
  wrap.querySelectorAll('[data-lib-del]').forEach((btn) => {
    btn.onclick = (ev) => {
      ev.stopPropagation();
      const item = store.mp3Library.find((x) => x.id === btn.dataset.libDel);
      if (item) openDeleteLibraryModal(item);
    };
  });

  if ($('quick-picker-modal').classList.contains('open')) {
    renderQuickPickerLibrary();
  }
}

// ==================== DELETE LIBRARY TRACK MODAL ====================
function openDeleteLibraryModal(item) {
  if (!item) return;
  store.pendingDeleteId = item.id;
  const cat = inferLibraryCategory(item);
  const mb = ((item.sizeBytes || 0) / 1048576).toFixed(1);
  $('del-lib-art').innerHTML = renderCategoryCoverSvg(cat);
  $('del-lib-name').textContent = item.title || 'MP3';
  $('del-lib-meta').textContent = `${tCategory(cat)} • ${cleanLibraryReciter(item.reciter) || t('uploadedMp3')} • ${mb} MB`;
  $('delete-lib-modal').classList.add('open');
}

async function confirmDeleteLibraryTrack() {
  const id = store.pendingDeleteId;
  const item = store.mp3Library.find((x) => x.id === id);
  if (!item) {
    $('delete-lib-modal').classList.remove('open');
    return;
  }
  const btn = $('btn-confirm-delete-lib');
  btn.disabled = true;
  try {
    if (store.previewId === `lib:${item.id}`) stopLocalPreview();
    if (item.storagePath) {
      await deleteMp3FromSupabase(item.storagePath);
    }
    const next = store.mp3Library.filter((x) => x.id !== item.id);
    store.mp3Library = next;
    store.favorites.library = store.favorites.library.filter((fid) => fid !== item.id);
    saveFavorites();
    await writeLibrary(next);
    renderLibrary();
    $('delete-lib-modal').classList.remove('open');
    toast(t('toastTrackDeleted'));
  } catch (e) {
    toast('Delete failed: ' + (e?.message || 'error'));
  } finally {
    store.pendingDeleteId = null;
    btn.disabled = false;
  }
}

// ==================== TAB 3: SCHEDULES & ADHAN ====================
function renderSchedules() {
  const wrap = $('schedule-list');
  if (!wrap) return;
  const list = store.config.schedules || [];
  if (!list.length) {
    wrap.innerHTML = `<div style="text-align:center;color:var(--muted);font-size:13px;padding:22px 8px">${escHtml(t('noSchedulesYet'))}</div>`;
    return;
  }

  wrap.innerHTML = list.map((s) => {
    const stName = ((store.config.stations || [])[s.stationIndex] || {}).name || s.label || 'Quran';
    return `
      <div class="sched-item">
        <div class="sched-main" data-edit="${s.id}">
          <div style="min-width:0">
            <div class="sched-time tabular">${escHtml(s.startTime)} – ${escHtml(s.endTime)}</div>
            <div class="sched-meta">${escHtml(tDaysMask(s.daysMask))} &bull; ${escHtml(s.label || stName)}</div>
          </div>
        </div>
        <div class="row-actions">
          <label class="switch"><input type="checkbox" data-toggle="${s.id}" ${s.enabled ? 'checked' : ''}><span class="slider"></span></label>
          <button type="button" class="icon-btn del-visible" data-del-sched="${s.id}" aria-label="${escHtml(t('deleteBtn'))}">${TRASH_SVG}</button>
        </div>
      </div>`;
  }).join('');

  wrap.querySelectorAll('[data-edit]').forEach((el) => {
    el.onclick = () => openScheduleModal(Number(el.dataset.edit));
  });
  wrap.querySelectorAll('[data-toggle]').forEach((el) => {
    el.onchange = () => {
      const id = Number(el.dataset.toggle);
      const updated = (store.config.schedules || []).map((x) => (x.id === id ? { ...x, enabled: el.checked } : x));
      saveConfigToCloud({ schedules: updated });
      toast(el.checked ? t('toastSchedOn') : t('toastSchedOff'));
    };
  });
  wrap.querySelectorAll('[data-del-sched]').forEach((btn) => {
    btn.onclick = () => {
      if (!confirm(t('confirmDeleteSched'))) return;
      const id = Number(btn.dataset.delSched);
      saveConfigToCloud({ schedules: (store.config.schedules || []).filter((x) => x.id !== id) });
      toast(t('toastDeletedSched'));
    };
  });
}

function populateAdhanPresetDropdowns() {
  const mainSel = $('cfg-adhan-preset');
  const fajrSel = $('cfg-fajr-adhan-preset');
  if (!mainSel || !fajrSel) return;

  const mainPresets = ADHAN_PRESETS.map((p) => `<option value="${escHtml(p.url)}">${escHtml(tAdhanPreset(p))}</option>`).join('');
  const fajrSorted = [...ADHAN_PRESETS].sort((a, b) => (b.fajr ? 1 : 0) - (a.fajr ? 1 : 0));
  const fajrPresets = fajrSorted.map((p) => `<option value="${escHtml(p.url)}">${escHtml(tAdhanPreset(p))}</option>`).join('');

  const libOpts = store.mp3Library.length
    ? `<optgroup label="${escHtml(t('myLibraryGroup'))}">${store.mp3Library.map((m) => `<option value="${escHtml(m.url)}">&#127925; ${escHtml(m.title)}</option>`).join('')}</optgroup>`
    : '';

  mainSel.innerHTML = `<optgroup label="${escHtml(t('verifiedVoices'))}">${mainPresets}</optgroup>${libOpts}<option value="__custom__">${escHtml(t('customUrlOpt'))}</option>`;
  fajrSel.innerHTML = `<option value="">${escHtml(t('sameAsMainAdhan'))}</option><optgroup label="${escHtml(t('verifiedVoices'))}">${fajrPresets}</optgroup>${libOpts}<option value="__custom__">${escHtml(t('customUrlOpt'))}</option>`;

  const curMain = store.config.adhanUrl || ADHAN_PRESETS[0].url;
  mainSel.value = Array.from(mainSel.options).some((o) => o.value === curMain) ? curMain : '__custom__';

  const curFajr = store.config.fajrAdhanUrl || '';
  if (!curFajr) {
    fajrSel.value = '';
    $('fajr-url-wrap').classList.add('hidden');
  } else {
    const match = Array.from(fajrSel.options).some((o) => o.value === curFajr);
    fajrSel.value = match ? curFajr : '__custom__';
    $('fajr-url-wrap').classList.toggle('hidden', match);
  }
}

function renderAdhanModeUI(mode) {
  const m = ['play', 'pause', 'off'].includes(mode) ? mode : 'play';
  document.querySelectorAll('#adhan-mode-seg .seg-btn').forEach((b) => {
    b.classList.toggle('active', b.dataset.adhanMode === m);
  });
  $('adhan-play-opts').classList.toggle('hidden', m !== 'play');
  $('adhan-pause-opts').classList.toggle('hidden', m !== 'pause');
  $('adhan-off-note').classList.toggle('hidden', m !== 'off');

  const badge = $('adhan-mode-badge');
  if (badge) {
    badge.textContent = m === 'play' ? t('modePlay') : (m === 'pause' ? t('modePause') : t('modeOff'));
    badge.className = m === 'play' ? 'badge-pill ok' : (m === 'pause' ? 'badge-pill warn' : 'badge-pill');
  }
}

function renderBoostUI(val) {
  const b = Number(val ?? 1);
  const key = b >= 1.8 ? '2' : (b >= 1.25 ? '1.5' : '1');
  document.querySelectorAll('#boost-mode-seg .seg-btn').forEach((btn) => {
    btn.classList.toggle('active', btn.dataset.boost === key);
  });
  const badge = $('boost-badge');
  if (badge) {
    badge.textContent = key === '2' ? t('boostMax') : (key === '1.5' ? t('boostLoud') : t('boostNormal'));
  }
}

// ==================== SETTINGS SELECTORS & CALIBRATION ====================
function populateLocalizedSelectors() {
  const citySel = $('cfg-city');
  const prevCity = store.config.city || 'Tunis';
  citySel.innerHTML = GOVERNORATES.map((g) => `<option value="${escHtml(g.id)}">${escHtml(tCity(g.id))}</option>`).join('');
  citySel.value = findGovernorate(prevCity).id;

  const methodSel = $('cfg-method');
  const prevMethod = store.config.calcMethod || 'TUNISIA';
  methodSel.innerHTML = CALC_METHODS.map((m) => `<option value="${m.id}">${escHtml(tCalcMethod(m))}</option>`).join('');
  methodSel.value = prevMethod;

  // Library Category Selectors
  const catOpts = LIBRARY_CATEGORIES.map((c) => `<option value="${c.id}">${escHtml(tCategory(c.id))}</option>`).join('');
  ['lib-cat', 'm-lib-cat', 'ren-lib-cat'].forEach((id) => {
    const el = $(id);
    if (!el) return;
    const prev = el.value || 'quran';
    el.innerHTML = catOpts;
    el.value = prev;
  });

  // Quick Picker Reciters (pinned + complete)
  const qpRec = $('qp-reciter');
  if (qpRec) {
    qpRec.innerHTML = store.reciters.slice(0, 60).map((r) => {
      const tag = r.rewaya !== 'Hafs' ? ` (${tRewaya(r)})` : '';
      return `<option value="${escHtml(r.key)}">${escHtml(tReciter(r))}${escHtml(tag)}</option>`;
    }).join('');
    qpRec.value = store.selectedReciterKey;
  }

  // Schedule days chips
  const mDays = $('m-days');
  const prevMask = getDaysMaskFromDOM() || 0x7F;
  mDays.innerHTML = '';
  for (let i = 0; i < 7; i++) {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = `day-chip ${prevMask & (1 << i) ? 'on' : ''}`;
    b.dataset.bit = String(i);
    b.textContent = tDay(i);
    b.onclick = () => b.classList.toggle('on');
    mDays.appendChild(b);
  }

  renderCalibrationGrid();
  populateAdhanPresetDropdowns();
  renderReciterHeader();
  renderReciterQuickChips();
  renderLibraryCategoryFilters();
}

function renderCalibrationGrid() {
  const grid = $('calib-grid');
  if (!grid) return;
  const offsets = getActiveOffsets();
  grid.innerHTML = PRAYER_KEYS.map((key, idx) => {
    const v = offsets[idx];
    const label = v > 0 ? `+${v}m` : `${v}m`;
    return `
      <div class="calib-cell">
        <div class="calib-name">${escHtml(tPrayer(key))}</div>
        <div class="calib-ctrl">
          <button type="button" class="calib-btn" data-cal-idx="${idx}" data-cal-delta="1">+</button>
          <span class="calib-val tabular">${label}</span>
          <button type="button" class="calib-btn" data-cal-idx="${idx}" data-cal-delta="-1">−</button>
        </div>
      </div>`;
  }).join('');

  grid.querySelectorAll('[data-cal-idx]').forEach((btn) => {
    btn.onclick = () => {
      const idx = Number(btn.dataset.calIdx);
      const delta = Number(btn.dataset.calDelta);
      const next = [...getActiveOffsets()];
      next[idx] = Math.max(-2, Math.min(2, next[idx] + delta));
      store.config.prayerOffsets = next;
      saveLocalOffsets(next);
      store.lastPrayerRowKey = '';
      renderCalibrationGrid();
      renderPrayerHero(new Date());
    };
  });
}

function hydrateSettings() {
  const mode = store.config.adhanMode || (store.config.adhanAutoPause === false ? 'off' : 'play');
  $('cfg-pre-min').value = String(store.config.prePauseMin ?? 1);
  $('cfg-dur-min').value = String(store.config.pauseDurationMin ?? 10);

  const adhanUrlEl = $('cfg-adhan-url');
  if (document.activeElement !== adhanUrlEl) adhanUrlEl.value = store.config.adhanUrl || ADHAN_PRESETS[0].url;
  const fajrUrlEl = $('cfg-fajr-adhan-url');
  if (document.activeElement !== fajrUrlEl) fajrUrlEl.value = store.config.fajrAdhanUrl || '';

  const av = $('cfg-adhan-vol');
  av.value = String(store.config.adhanVolume ?? 80);
  updateRangeUI(av, 'lbl-adhan-vol');
  const fav = $('cfg-fajr-adhan-vol');
  fav.value = String(store.config.fajrAdhanVolume ?? 55);
  updateRangeUI(fav, 'lbl-fajr-adhan-vol');
  $('cfg-adhan-resume').checked = store.config.resumeAfterAdhan !== false;

  populateAdhanPresetDropdowns();
  renderAdhanModeUI(mode);
  renderAutoNextBtn();
  renderBoostUI(store.config.volumeBoost ?? 1);

  $('cfg-fajr-en').checked = !!store.config.softFajrEnabled;
  const fv = $('cfg-fajr-vol');
  fv.value = String(store.config.softFajrVolume ?? 30);
  updateRangeUI(fv, 'lbl-fajr-vol');

  $('cfg-day-en').checked = !!store.config.daytimeEnabled;
  const dv = $('cfg-day-vol');
  dv.value = String(store.config.daytimeVolume ?? 70);
  updateRangeUI(dv, 'lbl-day-vol');

  $('cfg-city').value = findGovernorate(store.config.city || 'Tunis').id;
  $('cfg-method').value = store.config.calcMethod || 'TUNISIA';
  renderCalibrationGrid();

  const proxyInput = $('cfg-yt-proxy');
  if (document.activeElement !== proxyInput) proxyInput.value = store.config.ytProxyUrl || '';
  updateProxyIndicators();
}

// ==================== MP3 UPLOAD & EDIT ====================
function readAudioDurationSec(file) {
  return new Promise((resolve) => {
    const objUrl = URL.createObjectURL(file);
    const audio = new Audio();
    audio.preload = 'metadata';
    const done = (sec) => {
      clearTimeout(timer);
      URL.revokeObjectURL(objUrl);
      resolve(sec);
    };
    const timer = setTimeout(() => done(Math.max(1, Math.round(file.size / 16000))), 5000);
    audio.onloadedmetadata = () => {
      const d = Number(audio.duration);
      done(Number.isFinite(d) && d > 0 ? Math.round(d) : Math.max(1, Math.round(file.size / 16000)));
    };
    audio.onerror = () => done(Math.max(1, Math.round(file.size / 16000)));
    audio.src = objUrl;
  });
}

async function checkMp3BitrateHint(file, tipEl) {
  if (!tipEl) return;
  tipEl.classList.remove('show');
  tipEl.textContent = '';
  if (!file) return;
  const dur = await readAudioDurationSec(file);
  if (!dur || dur <= 0) return;
  const kbps = Math.round((file.size * 8) / (dur * 1000));
  if (kbps > 160) {
    tipEl.textContent = `~${kbps} kbps (${fmtMS(dur)}). ESP32 streams smoothest at ≤ 128 kbps — still uploads & plays fine.`;
    tipEl.classList.add('show');
  }
}

async function uploadMp3Core({ fileEl, titleEl, catEl, reciterEl, tipEl, progWrap, progBar, badge, btn, closeModalId = null }) {
  if (store.libUploading) { toast('Upload already in progress...'); return; }
  const file = fileEl?.files?.[0];
  if (!file) { toast('Choose an .mp3 file first'); return; }
  if (!file.name.toLowerCase().endsWith('.mp3') && file.type !== 'audio/mpeg') {
    setBanner(badge, 'err', 'Please select a valid .mp3 file.');
    return;
  }
  if (file.size > 50 * 1024 * 1024) {
    setBanner(badge, 'err', 'File exceeds 50 MB limit.');
    return;
  }

  store.libUploading = true;
  btn.disabled = true;
  progWrap.classList.remove('hidden');
  progBar.style.width = '5%';

  try {
    setBanner(badge, 'busy', 'Reading MP3 duration...');
    const durationSec = await readAudioDurationSec(file);
    const rawBase = file.name.replace(/\.mp3$/i, '');
    const title = titleEl.value.trim() || rawBase;
    const reciter = cleanLibraryReciter(reciterEl.value);
    const category = catEl?.value || inferLibraryCategory({ title, reciter });
    const safeSlug = rawBase.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-+|-+$/g, '').slice(0, 40) || 'track';
    const storagePath = `${Date.now()}-${safeSlug}.mp3`;

    setBanner(badge, 'busy', `Uploading "${title.slice(0, 26)}"...`);
    const publicUrl = await uploadMp3ToSupabase(file, storagePath, (pct) => {
      progBar.style.width = `${Math.max(6, pct)}%`;
      setBanner(badge, 'busy', `Uploading... ${pct}%`);
    });

    const item = {
      id: `lib_${Date.now()}`,
      title,
      reciter,
      category,
      storagePath,
      url: publicUrl,
      sizeBytes: file.size,
      durationSec,
      uploadedAt: Date.now()
    };

    const next = [item, ...store.mp3Library];
    store.mp3Library = next;
    renderLibrary();
    await writeLibrary(next);

    fileEl.value = '';
    titleEl.value = '';
    reciterEl.value = '';
    if (tipEl) tipEl.classList.remove('show');
    progBar.style.width = '100%';
    setBanner(badge, 'ok', `Uploaded "${title}" (${fmtMS(durationSec)})`);
    toast(`Saved "${title.slice(0, 26)}"`);

    if (closeModalId) {
      setTimeout(() => $(closeModalId)?.classList.remove('open'), 800);
    } else {
      setTimeout(() => {
        setBanner(badge, '', '');
        progWrap.classList.add('hidden');
      }, 4500);
    }
  } catch (err) {
    setBanner(badge, 'err', err?.message || 'Upload failed');
    toast((err?.message || 'Upload failed').slice(0, 64));
  } finally {
    store.libUploading = false;
    btn.disabled = false;
  }
}

function openUploadMp3Modal() {
  $('m-lib-file').value = '';
  $('m-lib-title').value = '';
  $('m-lib-reciter').value = '';
  $('m-lib-cat').value = 'quran';
  $('m-lib-bitrate-tip').classList.remove('show');
  $('m-lib-prog-wrap').classList.add('hidden');
  $('m-lib-prog-bar').style.width = '0%';
  setBanner($('m-lib-progress'), '', '');
  $('upload-mp3-modal').classList.add('open');
}

function openRenameModal(item) {
  if (!item) return;
  $('ren-lib-id').value = item.id;
  $('ren-lib-title').value = item.title || '';
  $('ren-lib-reciter').value = cleanLibraryReciter(item.reciter);
  $('ren-lib-cat').value = inferLibraryCategory(item);
  $('rename-lib-modal').classList.add('open');
  setTimeout(() => $('ren-lib-title').select(), 60);
}

async function saveLibraryRename() {
  const id = $('ren-lib-id').value;
  const newTitle = $('ren-lib-title').value.trim();
  const newReciter = cleanLibraryReciter($('ren-lib-reciter').value);
  const newCat = $('ren-lib-cat').value || 'quran';
  if (!newTitle) return;
  const idx = store.mp3Library.findIndex((x) => x.id === id);
  if (idx < 0) return;

  const oldItem = store.mp3Library[idx];
  const updatedItem = { ...oldItem, title: newTitle, reciter: newReciter, category: newCat };
  const next = store.mp3Library.map((x, i) => (i === idx ? updatedItem : x));
  store.mp3Library = next;

  try {
    await writeLibrary(next);
    const stations = (store.config.stations || []).map((s) =>
      s.url === oldItem.url ? { ...s, name: newTitle, subtitle: formatLibrarySubtitle(newReciter) } : s
    );
    if (stations.some((s, i) => s.name !== (store.config.stations || [])[i]?.name)) {
      await saveConfigToCloud({ stations });
    }
    $('rename-lib-modal').classList.remove('open');
    renderLibrary();
    renderState();
    toast(`Saved "${newTitle.slice(0, 28)}"`);
  } catch (e) {
    toast('Save failed: ' + (e?.message || 'error'));
  }
}

// ==================== QUICK PICKER MODAL ====================
function setQuickPickerTab(tab) {
  document.querySelectorAll('#qp-seg .seg-btn').forEach((b) => b.classList.toggle('active', b.dataset.qpTab === tab));
  document.querySelectorAll('#quick-picker-modal .seg-panel').forEach((p) => p.classList.remove('active'));
  $(`qp-panel-${tab}`)?.classList.add('active');
}

function renderQuickPickerStations() {
  const list = store.config.stations || [];
  const wrap = $('qp-station-list');
  wrap.innerHTML = list.map((st, i) => `
    <div class="audio-row" data-qp-st="${i}">
      <div class="audio-row-main">
        <div style="min-width:0">
          <div class="row-title">${escHtml(st.name)}</div>
          <div class="row-sub">${escHtml(st.subtitle || 'Quran Radio Live')}</div>
        </div>
      </div>
      <span style="color:var(--accent)">&#9654;</span>
    </div>`).join('');
  wrap.querySelectorAll('[data-qp-st]').forEach((el) => {
    el.onclick = () => {
      playStationQuick(Number(el.dataset.qpSt));
      $('quick-picker-modal').classList.remove('open');
    };
  });
}

function renderQuickPickerLibrary() {
  const wrap = $('qp-library-list');
  if (!store.mp3Library.length) {
    wrap.innerHTML = `<div style="text-align:center;color:var(--muted);font-size:12.5px;padding:18px 8px">${escHtml(t('noTracksYet'))}</div>`;
    return;
  }
  wrap.innerHTML = store.mp3Library.map((item) => {
    const cat = inferLibraryCategory(item);
    return `
      <div class="audio-row" data-qp-lib="${escHtml(item.id)}">
        <div class="audio-row-main">
          <div class="lib-art-box sm">${renderCategoryCoverSvg(cat)}</div>
          <div style="min-width:0">
            <div class="row-title">${escHtml(item.title)}</div>
            <div class="row-sub">${escHtml(cleanLibraryReciter(item.reciter) || t('uploadedMp3'))} &bull; ${item.durationSec ? fmtMS(item.durationSec) : '--:--'}</div>
          </div>
        </div>
        <span style="color:var(--accent)">&#9654;</span>
      </div>`;
  }).join('');
  wrap.querySelectorAll('[data-qp-lib]').forEach((el) => {
    el.onclick = () => {
      const item = store.mp3Library.find((x) => x.id === el.dataset.qpLib);
      if (item) {
        playLibraryTrack(item);
        $('quick-picker-modal').classList.remove('open');
      }
    };
  });
}

function renderQuickPickerSurahs(filterText = '') {
  const q = filterText.trim().toLowerCase();
  const wrap = $('qp-surah-list');
  const recKey = $('qp-reciter')?.value || store.selectedReciterKey;
  const rec = store.reciters.find((r) => r.key === recKey) || getSelectedReciter();
  const allowed = Array.isArray(rec?.surahSet) ? new Set(rec.surahSet) : null;
  const rows = SURAHS.filter((s) =>
    (!allowed || allowed.has(s.num)) &&
    (!q || s.en.toLowerCase().includes(q) || s.fr.toLowerCase().includes(q) || s.ar.includes(q) || s.pad.includes(q) || String(s.num) === q)
  );
  wrap.innerHTML = rows.slice(0, 45).map((s) => `
    <div class="audio-row" data-qp-surah="${s.num}">
      <div class="audio-row-main">
        <div class="surah-num tabular">${s.pad}</div>
        <div class="row-title">${escHtml(t('surahWord'))} ${escHtml(tSurahName(s))}</div>
      </div>
      <span style="color:var(--accent)">&#9654;</span>
    </div>`).join('') || `<div style="text-align:center;color:var(--muted);font-size:12.5px;padding:16px">${escHtml(t('noMatchingSurah'))}</div>`;

  wrap.querySelectorAll('[data-qp-surah]').forEach((el) => {
    el.onclick = () => {
      const rObj = store.reciters.find((r) => r.key === $('qp-reciter').value) || getSelectedReciter();
      playSurahDirect(rObj, Number(el.dataset.qpSurah));
      $('quick-picker-modal').classList.remove('open');
    };
  });
}

function openQuickPicker(tab = 'stations') {
  renderQuickPickerStations();
  renderQuickPickerLibrary();
  if ($('qp-reciter')) $('qp-reciter').value = store.selectedReciterKey;
  $('qp-surah-search').value = '';
  renderQuickPickerSurahs('');
  setQuickPickerTab(tab);
  $('quick-picker-modal').classList.add('open');
}

// ==================== SCHEDULE MODAL ====================
function getDaysMaskFromDOM() {
  let mask = 0;
  document.querySelectorAll('#m-days .day-chip.on').forEach((b) => {
    mask |= (1 << parseInt(b.dataset.bit, 10));
  });
  return mask;
}

function setDaysMask(mask) {
  document.querySelectorAll('#m-days .day-chip').forEach((b) => {
    b.classList.toggle('on', !!(mask & (1 << parseInt(b.dataset.bit, 10))));
  });
}

function openScheduleModal(id = 0) {
  const sel = $('m-station');
  const stOpts = (store.config.stations || []).map((s, i) => `<option value="st:${i}">${escHtml(s.name)}</option>`).join('');
  const libOpts = store.mp3Library.length
    ? `<optgroup label="${escHtml(t('myLibraryGroup'))}">${store.mp3Library.map((m) => `<option value="lib:${escHtml(m.id)}">${escHtml(m.title)}${m.durationSec ? ` (${fmtMS(m.durationSec)})` : ''}</option>`).join('')}</optgroup>`
    : '';
  sel.innerHTML = `<optgroup label="${escHtml(t('segRadios'))}">${stOpts}</optgroup>${libOpts}`;

  const existing = id ? (store.config.schedules || []).find((x) => x.id === id) : null;
  $('sched-modal-title').textContent = existing ? t('editSchedule') : t('newSchedule');
  $('m-sched-id').value = String(existing ? existing.id : 0);
  $('m-start').value = existing ? existing.startTime : '07:00';
  $('m-end').value = existing ? existing.endTime : '10:00';
  setDaysMask(existing ? existing.daysMask : 0x7F);
  sel.value = existing ? `st:${existing.stationIndex}` : 'st:0';
  $('m-label').value = existing ? existing.label : '';
  $('m-enabled').checked = existing ? existing.enabled : true;
  $('sched-modal').classList.add('open');
}

// ==================== ADHAN SETTINGS ACTIONS ====================
function getSelectedAdhanMode() {
  const active = document.querySelector('#adhan-mode-seg .seg-btn.active');
  return active ? active.dataset.adhanMode : (store.config.adhanMode || 'play');
}

function pushAdhanSettings(showToast = true) {
  const mode = getSelectedAdhanMode();
  const adhanUrl = $('cfg-adhan-url').value.trim() || ADHAN_PRESETS[0].url;
  const fajrPresetVal = $('cfg-fajr-adhan-preset').value;
  const fajrAdhanUrl = fajrPresetVal === ''
    ? ''
    : (fajrPresetVal === '__custom__' ? $('cfg-fajr-adhan-url').value.trim() : fajrPresetVal);
  const adhanVolume = parseInt($('cfg-adhan-vol').value, 10) || 80;
  const fajrAdhanVolume = parseInt($('cfg-fajr-adhan-vol').value, 10) || 55;
  const resumeAfterAdhan = $('cfg-adhan-resume').checked;
  const prePauseMin = parseInt($('cfg-pre-min').value, 10) || 1;
  const pauseDurationMin = parseInt($('cfg-dur-min').value, 10) || 10;

  if (mode === 'play' && !adhanUrl.startsWith('http://') && !adhanUrl.startsWith('https://')) {
    toast('Adhan URL must start with http:// or https://');
    return;
  }
  saveConfigToCloud({
    adhanMode: mode,
    adhanAutoPause: mode !== 'off',
    adhanUrl,
    fajrAdhanUrl,
    adhanVolume,
    fajrAdhanVolume,
    resumeAfterAdhan,
    prePauseMin,
    pauseDurationMin
  });
  renderAdhanModeUI(mode);
  if (showToast) toast(t('toastSavedAdhan'));
}

function triggerTestAdhan(prayerIdx = 1) {
  stopLocalPreview();
  const url = prayerIdx === 0
    ? ($('cfg-fajr-adhan-url').value.trim() || $('cfg-adhan-url').value.trim() || store.config.adhanUrl)
    : ($('cfg-adhan-url').value.trim() || store.config.adhanUrl);
  setOptimistic({
    mode: 'connecting',
    title: prayerIdx === 0 ? 'Adhan • Fajr' : 'Adhan',
    subtitle: t('adhanPlayerTitle'),
    isCustom: true,
    isYt: false
  });
  toast(prayerIdx === 0 ? t('testFajr') + '...' : t('testAdhan') + '...');
  sendControl({ action: 'testAdhan', prayerIdx, customUrl: url || '' });
}

// ==================== YOUTUBE RELAY (BETA) & REMOTE CLOUD OTA ====================
function normalizeProxyUrl(raw) {
  const s = String(raw || '').trim();
  if (!s) return '';
  try {
    const u = new URL(s);
    const p = u.pathname.replace(/\/+(health|info|stream|prepare|audio\/.*|ota\/.*)$/i, '').replace(/\/+$/, '');
    return `${u.origin}${p}`;
  } catch (_) {
    return s.replace(/\/+$/, '');
  }
}

function extractYouTubeId(url) {
  if (!url) return null;
  const raw = String(url).trim();
  if (/^[A-Za-z0-9_-]{11}$/.test(raw)) return raw;
  try {
    const u = new URL(raw);
    const host = u.hostname.toLowerCase();
    const parts = u.pathname.split('/').filter(Boolean);
    if ((host === 'youtu.be' || host === 'www.youtu.be') && parts[0] && /^[A-Za-z0-9_-]{11}$/.test(parts[0])) return parts[0];
    const vParam = u.searchParams.get('v');
    if (vParam && /^[A-Za-z0-9_-]{11}$/.test(vParam)) return vParam;
    if (parts.length >= 2 && ['shorts', 'embed', 'live', 'v'].includes(parts[0]) && /^[A-Za-z0-9_-]{11}$/.test(parts[1])) return parts[1];
  } catch (_) {}
  const m = raw.match(/(?:[?&]v=|youtu\.be\/|(?:shorts|embed|live)\/)([A-Za-z0-9_-]{11})(?:[&?#/]|$)/);
  return m ? m[1] : null;
}

async function fetchWithTimeout(url, opts = {}, timeoutMs = 45000) {
  const ctrl = new AbortController();
  const timer = setTimeout(() => ctrl.abort(), timeoutMs);
  try { return await fetch(url, { ...opts, signal: ctrl.signal }); }
  finally { clearTimeout(timer); }
}

function updateProxyIndicators(status = null, detail = '') {
  const proxy = normalizeProxyUrl(store.config.ytProxyUrl);
  const pill = $('settings-proxy-pill');
  const warn = $('yt-proxy-warn');
  if (warn) warn.classList.toggle('show', !proxy);
  if (!pill) return;
  if (!proxy) { pill.className = 'badge-pill'; pill.textContent = 'Not Set'; return; }
  if (status === 'busy') { pill.className = 'badge-pill warn'; pill.textContent = 'Testing...'; }
  else if (status === 'ok') { pill.className = 'badge-pill ok'; pill.textContent = detail || 'Online'; }
  else if (status === 'err') { pill.className = 'badge-pill err'; pill.textContent = detail || 'Offline'; }
  else { pill.className = 'badge-pill'; pill.textContent = 'Ready'; }
}

async function testProxyHealth(customUrl = null) {
  const proxy = normalizeProxyUrl(customUrl ?? $('cfg-yt-proxy').value);
  if (!proxy) { toast('Enter relay URL first'); return; }
  updateProxyIndicators('busy');
  const t0 = performance.now();
  try {
    const res = await fetchWithTimeout(`${proxy}/health`, {}, 15000);
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    const data = await res.json();
    const ms = Math.round(performance.now() - t0);
    const ver = data.version ? `v${data.version}` : 'v1.0';
    updateProxyIndicators('ok', `${ver} (${ms}ms)`);
    toast(`Relay online: ${ver} (${ms}ms)`);
  } catch (_) {
    updateProxyIndicators('err', 'Offline');
    toast('Relay unreachable (cold start? retry in 20s)');
  }
}

function showYtPreview(meta) {
  store.currentYtPreview = meta;
  $('yt-thumb').src = meta.thumbnail || `https://i.ytimg.com/vi/${meta.id}/hqdefault.jpg`;
  $('yt-title').textContent = meta.title || 'YouTube Video';
  $('yt-author').textContent = meta.author || 'YouTube';
  $('yt-preview').classList.add('show');
}

async function fetchYouTubePreview(rawUrl) {
  setBanner($('yt-progress'), '', '');
  const id = extractYouTubeId(rawUrl);
  if (!id) {
    $('yt-preview').classList.remove('show');
    store.currentYtPreview = null;
    return;
  }
  const cleanUrl = `https://www.youtube.com/watch?v=${id}`;
  const fallback = { id, url: cleanUrl, title: `YouTube (${id})`, author: 'YouTube', thumbnail: `https://i.ytimg.com/vi/${id}/hqdefault.jpg` };
  showYtPreview(fallback);

  const proxy = normalizeProxyUrl(store.config.ytProxyUrl);
  if (proxy) {
    try {
      const r = await fetch(`${proxy}/info?url=${encodeURIComponent(cleanUrl)}`);
      if (r.ok) {
        const d = await r.json();
        showYtPreview({ id, url: cleanUrl, title: d.title || fallback.title, author: d.author || 'YouTube', thumbnail: d.thumbnail || fallback.thumbnail });
        return;
      }
    } catch (_) {}
  }
  try {
    const r = await fetch(`https://www.youtube.com/oembed?url=${encodeURIComponent(cleanUrl)}&format=json`);
    if (r.ok) {
      const d = await r.json();
      showYtPreview({ id, url: cleanUrl, title: d.title || fallback.title, author: d.author_name || 'YouTube', thumbnail: d.thumbnail_url || fallback.thumbnail });
    }
  } catch (_) {}
}

async function playYouTubeOnClock(meta) {
  const proxy = normalizeProxyUrl(store.config.ytProxyUrl);
  const badge = $('yt-progress');
  const btn = $('btn-yt-play');
  if (!proxy) { setBanner(badge, 'err', t('ytNotSetWarn')); return; }
  const cleanId = extractYouTubeId(meta.url || meta.id);
  if (!cleanId || store.ytPreparing) return;
  const cleanUrl = `https://www.youtube.com/watch?v=${cleanId}`;

  store.ytPreparing = true;
  if (btn) btn.disabled = true;

  try {
    setBanner(badge, 'busy', 'Waking relay...');
    let woke = false;
    for (let i = 0; i < 2; i++) {
      try {
        const hr = await fetchWithTimeout(`${proxy}/health`, {}, 35000);
        if (hr.ok) { woke = true; break; }
      } catch (_) {}
    }
    if (!woke) throw new Error('Relay server did not wake up');

    setBanner(badge, 'busy', 'Preparing MP3...');
    const pr = await fetchWithTimeout(`${proxy}/prepare?url=${encodeURIComponent(cleanUrl)}`, { method: 'POST' }, 95000);
    let pdata = {};
    try { pdata = await pr.json(); } catch (_) {}

    let readyUrl = '';
    let finalTitle = meta.title || `YouTube (${cleanId})`;
    let finalAuthor = meta.author || 'YouTube';
    let finalThumb = meta.thumbnail || `https://i.ytimg.com/vi/${cleanId}/hqdefault.jpg`;

    if (pr.status === 404) {
      readyUrl = `${proxy}/stream?url=${encodeURIComponent(cleanUrl)}`;
    } else if (!pr.ok) {
      const detail = pdata.detail || {};
      throw new Error((typeof detail === 'string' ? detail : detail.message || detail.hint) || `Relay HTTP ${pr.status}`);
    } else {
      finalTitle = pdata.title || finalTitle;
      finalAuthor = pdata.author || finalAuthor;
      finalThumb = pdata.thumbnail || finalThumb;
      const audioPath = pdata.audioPath || `/audio/${cleanId}.mp3`;
      readyUrl = audioPath.startsWith('http') ? audioPath : `${proxy}${audioPath}`;
    }

    const subtitle = `YouTube • ${finalAuthor}`;
    const durSec = Number(pdata.duration || pdata.durationSec || 0);
    setOptimistic({ mode: 'connecting', title: finalTitle, subtitle, durationSec: durSec, isCustom: true, isYt: true });
    await sendControl({ action: 'play', customUrl: readyUrl, customTitle: finalTitle, customSubtitle: subtitle, durationSec: durSec });

    const nextHist = [{ id: cleanId, url: cleanUrl, title: finalTitle, author: finalAuthor, thumbnail: finalThumb, playedAt: Date.now() }, ...store.ytHistory.filter((x) => x.id !== cleanId)].slice(0, 12);
    store.ytHistory = nextHist;
    renderYtHistory();
    await writeYtHistory(nextHist);

    setBanner(badge, 'ok', 'Sent to Clock!');
    toast(`Playing "${finalTitle.slice(0, 26)}"`);
    setTimeout(() => setBanner(badge, '', ''), 5000);
  } catch (err) {
    setBanner(badge, 'err', err?.message || 'YouTube relay failed');
  } finally {
    store.ytPreparing = false;
    if (btn) btn.disabled = false;
  }
}

function renderYtHistory() {
  const wrap = $('yt-history-list');
  if (!wrap) return;
  if (!store.ytHistory.length) {
    wrap.innerHTML = `<div style="text-align:center;color:var(--muted);font-size:12px;padding:12px">${escHtml(t('ytEmptyHist'))}</div>`;
    return;
  }
  wrap.innerHTML = store.ytHistory.map((item, idx) => `
    <div class="yt-hist-row" data-yt-replay="${idx}">
      <img class="yt-hist-thumb" src="${escHtml(item.thumbnail || '')}" alt="">
      <div style="min-width:0;flex:1">
        <div class="row-title">${escHtml(item.title || 'YouTube')}</div>
        <div class="row-sub">${escHtml(item.author || 'YouTube')}</div>
      </div>
      <button type="button" class="icon-btn del" data-yt-del="${idx}" aria-label="Remove">&#10005;</button>
    </div>`).join('');

  wrap.querySelectorAll('[data-yt-replay]').forEach((el) => {
    el.onclick = (ev) => {
      if (ev.target.closest('[data-yt-del]')) return;
      const item = store.ytHistory[Number(el.dataset.ytReplay)];
      if (!item) return;
      $('yt-url-input').value = item.url;
      showYtPreview(item);
      playYouTubeOnClock(item);
    };
  });
  wrap.querySelectorAll('[data-yt-del]').forEach((btn) => {
    btn.onclick = async (ev) => {
      ev.stopPropagation();
      store.ytHistory = store.ytHistory.filter((_, i) => i !== Number(btn.dataset.ytDel));
      renderYtHistory();
      await writeYtHistory(store.ytHistory);
    };
  });
}

function updateCloudOtaTracker(s, online) {
  if (!store.cloudOtaStartedAt) return;
  const badge = $('cloud-ota-progress');
  const bar = $('cloud-ota-prog-bar');
  const btn = $('btn-cloud-ota');
  const st = String(s.otaStatus || '');
  const lastSeenMs = Number(s.lastSeen || 0) * 1000;

  if (!online && Date.now() - store.cloudOtaStartedAt > 210000) {
    store.cloudOtaStartedAt = 0;
    store.cloudOtaSawReboot = false;
    store.cloudOtaBusy = false;
    if (btn) btn.disabled = false;
    setBanner(badge, 'err', 'Clock offline — OTA status stale. Check clock power/Wi-Fi.');
    return;
  }

  if (st === 'preparing') {
    setBanner(badge, 'busy', 'ESP32 preparing (freeing RAM)...');
    if (bar) bar.style.width = '68%';
  } else if (st === 'downloading') {
    setBanner(badge, 'busy', 'ESP32 downloading & flashing firmware...');
    if (bar) bar.style.width = '82%';
  } else if (st === 'flashed_rebooting') {
    store.cloudOtaSawReboot = true;
    setBanner(badge, 'busy', 'Flashed! Rebooting into new firmware...');
    if (bar) bar.style.width = '95%';
  } else if (st.startsWith('error')) {
    store.cloudOtaStartedAt = 0;
    store.cloudOtaBusy = false;
    if (btn) btn.disabled = false;
    setBanner(badge, 'err', `OTA failed: ${st}`);
  } else if (online && st === 'idle' && (store.cloudOtaSawReboot || (lastSeenMs > store.cloudOtaStartedAt + 8000 && s.firmwareVersion && s.firmwareVersion !== store.cloudOtaPrevVer))) {
    store.cloudOtaStartedAt = 0;
    store.cloudOtaSawReboot = false;
    store.cloudOtaBusy = false;
    if (btn) btn.disabled = false;
    if (bar) bar.style.width = '100%';
    setBanner(badge, 'ok', `Update Complete! (${s.firmwareVersion || 'OK'})`);
    toast(`Firmware updated (${s.firmwareVersion || 'OK'})!`);
    clearOtaCommand().catch(() => {});
  }
}

async function runCloudOtaUpload() {
  if (store.cloudOtaBusy) { toast('OTA already in progress'); return; }
  const proxy = normalizeProxyUrl(store.config.ytProxyUrl);
  const file = $('cloud-ota-file')?.files?.[0];
  const badge = $('cloud-ota-progress');
  const wrap = $('cloud-ota-prog-wrap');
  const bar = $('cloud-ota-prog-bar');
  const btn = $('btn-cloud-ota');

  if (!proxy) {
    toast('Configure your Render Relay URL in YouTube Relay (Beta) first');
    $('yt-beta-card').open = true;
    $('cfg-yt-proxy').focus();
    return;
  }
  if (!file) { toast('Select a compiled firmware.bin first'); return; }
  if (file.size < 1024 || file.size > 2 * 1024 * 1024) {
    setBanner(badge, 'err', 'Invalid file size (1 KB – 2 MB)');
    return;
  }
  const head = new Uint8Array(await file.slice(0, 1).arrayBuffer());
  if (head[0] !== 0xE9) {
    setBanner(badge, 'err', 'Invalid ESP32 binary (missing 0xE9 magic byte)');
    return;
  }

  store.cloudOtaBusy = true;
  store.cloudOtaSawReboot = false;
  store.cloudOtaPrevVer = store.deviceState.firmwareVersion || '';
  btn.disabled = true;
  wrap.classList.remove('hidden');
  bar.style.width = '6%';

  try {
    const rawBuf = await file.arrayBuffer();
    const head = new Uint8Array(rawBuf, 0, 1);
    if (head[0] !== 0xE9) {
      throw new Error('Invalid ESP32 binary (missing 0xE9 magic byte)');
    }
    const hashBuf = await crypto.subtle.digest('SHA-256', rawBuf);
    const localSha256 = Array.from(new Uint8Array(hashBuf))
      .map((b) => b.toString(16).padStart(2, '0'))
      .join('');
    const idToken = await getOwnerIdToken();

    setBanner(badge, 'busy', 'Waking cloud relay...');
    let woke = false;
    for (let i = 0; i < 2; i++) {
      try {
        const hr = await fetchWithTimeout(`${proxy}/health`, {}, 35000);
        if (hr.ok) { woke = true; break; }
      } catch (_) {}
    }
    if (!woke) throw new Error('Relay server did not respond');
    bar.style.width = '18%';

    setBanner(badge, 'busy', `Uploading ${file.name}...`);
    const uploadResp = await new Promise((resolve, reject) => {
      const form = new FormData();
      form.append('file', file, file.name);
      const xhr = new XMLHttpRequest();
      xhr.open('POST', `${proxy}/ota/upload`, true);
      xhr.setRequestHeader('Authorization', `Bearer ${idToken}`);
      xhr.timeout = 90000;
      xhr.upload.onprogress = (ev) => {
        if (ev.lengthComputable) {
          const pct = Math.round((ev.loaded / ev.total) * 100);
          bar.style.width = `${18 + Math.round(pct * 0.42)}%`;
          setBanner(badge, 'busy', `Uploading firmware... ${pct}%`);
        }
      };
      xhr.onload = () => {
        let j = {};
        try { j = JSON.parse(xhr.responseText || '{}'); } catch (_) {}
        if (xhr.status >= 200 && xhr.status < 300) resolve(j);
        else reject(new Error(j.detail || `Upload failed (HTTP ${xhr.status})`));
      };
      xhr.onerror = () => reject(new Error('Network error uploading firmware'));
      xhr.ontimeout = () => reject(new Error('Upload timed out'));
      xhr.send(form);
    });

    const remoteSha256 = String(uploadResp.sha256 || '').trim().toLowerCase();
    if (!remoteSha256 || remoteSha256 !== localSha256) {
      throw new Error('Uploaded firmware SHA-256 mismatch — OTA aborted');
    }

    const cmdId = Date.now();
    store.cloudOtaStartedAt = cmdId;
    bar.style.width = '64%';
    setBanner(badge, 'busy', 'Sending verified OTA command to clock...');
    const fwUrl = `${proxy}${uploadResp.path || '/ota/firmware.bin'}?v=${cmdId}`;
    await writeOtaCommand({
      cmdId,
      url: fwUrl,
      version: file.name,
      size: uploadResp.sizeBytes || file.size,
      sha256: localSha256
    });

    setBanner(badge, 'busy', 'OTA queued! Waiting for clock to download & reboot...');
    toast('Remote OTA sent!');

    setTimeout(() => {
      if (store.cloudOtaBusy && store.cloudOtaStartedAt === cmdId) {
        store.cloudOtaBusy = false;
        btn.disabled = false;
      }
    }, 120000);
  } catch (err) {
    store.cloudOtaBusy = false;
    store.cloudOtaStartedAt = 0;
    btn.disabled = false;
    setBanner(badge, 'err', err?.message || 'Cloud OTA failed');
  }
}

// ==================== LANGUAGE REFRESH ====================
function refreshLanguageUI() {
  applyDocumentDirection();
  applyStaticI18n(document);
  document.querySelectorAll('#lang-seg .seg-btn, .auth-lang-btn').forEach((b) => {
    b.classList.toggle('active', b.dataset.lang === getLang());
  });
  store.lastPrayerRowKey = '';
  populateLocalizedSelectors();
  renderSurahs();
  renderStations();
  renderApiRadios();
  renderLibrary();
  renderSchedules();
  renderYtHistory();
  hydrateSettings();
  renderState();
  updatePreviewButtonsUI();
}

// ==================== INIT & EVENT WIRING ====================
function initStaticDOM() {
  const wf = $('waveform');
  [10, 16, 24, 14, 30, 20, 34, 24, 36, 26, 20, 32, 38, 28, 22, 34, 26, 18, 30, 22, 16, 28, 18, 12].forEach((h, i) => {
    const sp = document.createElement('span');
    sp.style.height = `${h}px`;
    sp.style.animationDelay = `${(i * 0.06).toFixed(2)}s`;
    wf.appendChild(sp);
  });

  applyTheme(store.theme);
  refreshLanguageUI();

  // Hydrate full MP3Quran API v3 catalogs asynchronously (cached 24h in localStorage)
  fetchRecitersCatalog().then((list) => {
    if (Array.isArray(list) && list.length) {
      store.reciters = list;
      populateLocalizedSelectors();
      renderSurahs();
      if ($('reciter-modal').classList.contains('open')) {
        renderReciterModalList($('reciter-modal-search').value);
      }
    }
  });

  fetchRadiosCatalog().then((radios) => {
    if (Array.isArray(radios) && radios.length) {
      store.apiRadios = radios;
      renderApiRadios();
    }
  });
}

function bindEvents() {
  // Navigation
  document.querySelectorAll('.nav-btn').forEach((btn) => {
    btn.onclick = () => switchTab(btn.dataset.tab);
  });
  $('home-status-chip').onclick = jumpToTelemetry;
  $('sidebar-status-chip').onclick = jumpToTelemetry;

  // Modals close
  document.querySelectorAll('[data-close]').forEach((b) => {
    b.onclick = () => $(b.dataset.close)?.classList.remove('open');
  });
  document.querySelectorAll('.modal-bg').forEach((bg) => {
    bg.onclick = (e) => { if (e.target === bg) bg.classList.remove('open'); };
  });

  // Home Shelf & Quick Picker
  $('np-title-btn').onclick = () => openQuickPicker('stations');
  $('np-rename-btn').onclick = (ev) => {
    ev.stopPropagation();
    const item = store.mp3Library.find((x) => x.id === ev.currentTarget.dataset.libId);
    if (item) openRenameModal(item);
  };
  $('btn-shelf-upload').onclick = openUploadMp3Modal;
  $('btn-shelf-seeall').onclick = () => { switchTab('audio'); switchAudioSeg('library'); };
  if ($('btn-shelf-playall')) $('btn-shelf-playall').onclick = playAllLibrary;
  if ($('btn-lib-playall')) $('btn-lib-playall').onclick = playAllLibrary;

  // Transport controls (True Pause / Resume on finite tracks, Stop/Reconnect on live radio)
  $('play-btn').onclick = () => {
    const online = isClockOnline();
    const opt = getActiveOptimistic();
    const activePlaying = (opt && opt.mode === 'connecting') || (online && (store.deviceState.isPlaying || store.deviceState.buffering));
    const isFiniteTrack = !store.localIsLive && store.localDurationSec > 0;
    if (activePlaying) {
      if (isFiniteTrack && !store.deviceState.adhanPlaying) {
        const keepSec = Math.max(0, Math.floor(store.localElapsedSec || Number(store.deviceState.elapsedSec || 0)));
        const keepDur = Math.max(0, Math.floor(store.localDurationSec || Number(store.deviceState.durationSec || 0)));
        setOptimistic({
          mode: 'stopping',
          isPaused: true,
          elapsedSec: keepSec,
          durationSec: keepDur,
          title: store.deviceState.currentStationName,
          subtitle: store.deviceState.currentStationSubtitle
        });
        toast(t('pausing'));
        sendControl({ action: 'pause' });
      } else {
        setOptimistic({ mode: 'stopping' });
        toast(t('stopping'));
        sendControl({ action: 'stop' });
      }
    } else if (online && (store.deviceState.isPaused || (opt && opt.mode === 'stopping' && opt.isPaused)) && isFiniteTrack) {
      const keepSec = Math.max(0, Math.floor(store.localElapsedSec || Number(store.deviceState.elapsedSec || 0)));
      setOptimistic({
        mode: 'connecting',
        isResume: true,
        elapsedSec: keepSec,
        title: store.deviceState.currentStationName || 'Resuming',
        subtitle: store.deviceState.currentStationSubtitle || '',
        durationSec: store.localDurationSec,
        isCustom: !!store.deviceState.isCustomStream
      });
      toast(t('resuming'));
      sendControl({ action: 'resume' });
    } else {
      const idx = store.deviceState.currentStationIdx ?? 0;
      const st = (store.config.stations || [])[idx] || {};
      setOptimistic({
        mode: 'connecting',
        stationIdx: idx,
        title: store.deviceState.currentStationName || st.name || 'Quran Radio',
        subtitle: st.subtitle || 'Quran Radio Live',
        isCustom: false
      });
      toast(t('connecting'));
      sendControl({ action: 'play', stationIdx: idx });
    }
  };

  const skipRelative = (deltaSec) => {
    if (store.localIsLive || store.localDurationSec <= 0) return;
    const targetSec = Math.max(0, Math.min(store.localDurationSec - 1, Math.floor(store.localElapsedSec + deltaSec)));
    const targetPct = Math.round((targetSec / store.localDurationSec) * 100);
    store.localElapsedSec = targetSec;
    store.lastSeekSentMs = Date.now();
    renderTimelineUI(true);
    toast(`${deltaSec > 0 ? '+' : ''}${deltaSec}s → ${fmtMS(targetSec)}`);
    sendControl({ action: 'seek', seekSec: targetSec, seekPct: targetPct });
  };
  if ($('btn-rew-15')) $('btn-rew-15').onclick = () => skipRelative(-15);
  if ($('btn-fwd-15')) $('btn-fwd-15').onclick = () => skipRelative(15);

  $('btn-prev').onclick = () => {
    const list = store.config.stations || [];
    const cur = store.deviceState.currentStationIdx ?? 0;
    const nextIdx = list.length ? (cur - 1 + list.length) % list.length : 0;
    const st = list[nextIdx] || {};
    setOptimistic({ mode: 'connecting', stationIdx: nextIdx, title: st.name || 'Previous', subtitle: st.subtitle || '', isCustom: false });
    sendControl({ action: 'prev' });
  };

  $('btn-next').onclick = () => {
    const list = store.config.stations || [];
    const cur = store.deviceState.currentStationIdx ?? 0;
    const nextIdx = list.length ? (cur + 1) % list.length : 0;
    const st = list[nextIdx] || {};
    setOptimistic({ mode: 'connecting', stationIdx: nextIdx, title: st.name || 'Next', subtitle: st.subtitle || '', isCustom: false });
    sendControl({ action: 'next' });
  };

  $('btn-autonext').onclick = () => {
    const cur = store.config.autoNextMode || 'next';
    const nextMode = cur === 'next' ? 'repeat' : (cur === 'repeat' ? 'off' : 'next');
    saveConfigToCloud({ autoNextMode: nextMode });
    renderAutoNextBtn();
  };

  // Sleep Timer modal
  $('btn-sleep').onclick = () => {
    renderSleepUI();
    $('sleep-modal').classList.add('open');
  };
  document.querySelectorAll('#sleep-options .sleep-opt').forEach((btn) => {
    btn.onclick = () => setSleepTimer(btn.dataset.sleep);
  });

  // Seek slider
  const seekSlider = $('seek-slider');
  seekSlider.oninput = () => {
    store.seekDragging = true;
    const maxVal = Math.max(1, parseInt(seekSlider.max, 10) || 1);
    const val = parseInt(seekSlider.value, 10) || 0;
    seekSlider.style.setProperty('--pct', `${Math.min(100, (val / maxVal) * 100).toFixed(1)}%`);
    $('tl-elapsed').textContent = fmtMS(val);
  };
  seekSlider.onchange = () => {
    store.seekDragging = false;
    if (store.localIsLive || store.localDurationSec <= 0) return;
    const targetSec = Math.max(0, Math.min(store.localDurationSec - 1, parseInt(seekSlider.value, 10) || 0));
    const targetPct = Math.round((targetSec / store.localDurationSec) * 100);
    store.localElapsedSec = targetSec;
    store.lastSeekSentMs = Date.now();
    renderTimelineUI(true);
    toast(`${t('toastSeeking')} ${fmtMS(targetSec)}`);
    sendControl({ action: 'seek', seekSec: targetSec, seekPct: targetPct });
  };

  // Volume slider (debounced 180ms on input, immediate on change, ACK-locked against stale RTDB snapshots)
  const volSlider = $('vol-slider');
  let volDebounceTimer = null;
  volSlider.oninput = () => {
    store.volDragging = true;
    const v = parseInt(volSlider.value, 10);
    store.volLockUntilMs = Date.now() + 2500;
    updateRangeUI(volSlider);
    $('vol-val').textContent = `${v}%`;
    if (volDebounceTimer) clearTimeout(volDebounceTimer);
    volDebounceTimer = setTimeout(() => {
      volDebounceTimer = null;
      if (store.lastSentVol !== v) {
        store.lastSentVol = v;
        store.volLockUntilMs = Date.now() + 2500;
        sendControl({ action: 'volume', volume: v });
      }
    }, 180);
  };
  volSlider.onchange = () => {
    if (volDebounceTimer) {
      clearTimeout(volDebounceTimer);
      volDebounceTimer = null;
    }
    store.volDragging = false;
    const v = parseInt(volSlider.value, 10);
    store.lastSentVol = v;
    store.volLockUntilMs = Date.now() + 2500;
    sendControl({ action: 'volume', volume: v });
    saveConfigToCloud({ volume: v });
  };

  // Tab 2: Quran & Audio segments + Reciter Picker Modal
  document.querySelectorAll('#audio-seg .seg-btn').forEach((b) => {
    b.onclick = () => switchAudioSeg(b.dataset.seg);
  });
  $('btn-open-reciter-picker').onclick = () => {
    $('reciter-modal-search').value = '';
    renderReciterModalList('');
    $('reciter-modal').classList.add('open');
    setTimeout(() => $('reciter-modal-search').focus(), 80);
  };
  $('reciter-modal-search').oninput = (e) => renderReciterModalList(e.target.value);
  $('surah-search').oninput = renderSurahs;
  $('api-radio-search').oninput = renderApiRadios;

  // Quick Picker Modal controls
  document.querySelectorAll('#qp-seg .seg-btn').forEach((b) => {
    b.onclick = () => setQuickPickerTab(b.dataset.qpTab);
  });
  $('qp-reciter').onchange = () => renderQuickPickerSurahs($('qp-surah-search').value);
  $('qp-surah-search').oninput = (e) => renderQuickPickerSurahs(e.target.value);
  $('btn-qp-upload').onclick = () => {
    $('quick-picker-modal').classList.remove('open');
    openUploadMp3Modal();
  };

  // MP3 Upload (Tab 2 & Home Modal) + Delete Confirmation
  $('lib-file').onchange = (e) => {
    setBanner($('lib-progress'), '', '');
    const f = e.target.files?.[0];
    if (f && !$('lib-title').value.trim()) {
      const base = f.name.replace(/\.mp3$/i, '');
      $('lib-title').value = base;
      $('lib-cat').value = inferLibraryCategory({ title: base });
    }
    checkMp3BitrateHint(f, $('lib-bitrate-tip'));
  };
  $('btn-lib-upload').onclick = () => uploadMp3Core({
    fileEl: $('lib-file'), titleEl: $('lib-title'), catEl: $('lib-cat'), reciterEl: $('lib-reciter'),
    tipEl: $('lib-bitrate-tip'), progWrap: $('lib-prog-wrap'), progBar: $('lib-prog-bar'),
    badge: $('lib-progress'), btn: $('btn-lib-upload')
  });

  $('m-lib-file').onchange = (e) => {
    setBanner($('m-lib-progress'), '', '');
    const f = e.target.files?.[0];
    if (f && !$('m-lib-title').value.trim()) {
      const base = f.name.replace(/\.mp3$/i, '');
      $('m-lib-title').value = base;
      $('m-lib-cat').value = inferLibraryCategory({ title: base });
    }
    checkMp3BitrateHint(f, $('m-lib-bitrate-tip'));
  };
  $('btn-m-lib-upload').onclick = () => uploadMp3Core({
    fileEl: $('m-lib-file'), titleEl: $('m-lib-title'), catEl: $('m-lib-cat'), reciterEl: $('m-lib-reciter'),
    tipEl: $('m-lib-bitrate-tip'), progWrap: $('m-lib-prog-wrap'), progBar: $('m-lib-prog-bar'),
    badge: $('m-lib-progress'), btn: $('btn-m-lib-upload'), closeModalId: 'upload-mp3-modal'
  });

  $('btn-save-rename').onclick = saveLibraryRename;
  $('ren-lib-title').onkeydown = (e) => { if (e.key === 'Enter') { e.preventDefault(); saveLibraryRename(); } };
  $('btn-confirm-delete-lib').onclick = confirmDeleteLibraryTrack;

  // Custom Station Modal
  $('btn-add-station').onclick = () => {
    $('st-name').value = '';
    $('st-sub').value = 'Quran Radio Live';
    $('st-url').value = '';
    $('station-modal').classList.add('open');
  };
  $('btn-save-station').onclick = () => {
    const name = $('st-name').value.trim();
    const subtitle = $('st-sub').value.trim();
    const url = $('st-url').value.trim();
    if (!name || (!url.startsWith('http://') && !url.startsWith('https://'))) {
      toast('Enter name & valid http(s):// URL');
      return;
    }
    const stations = [...(store.config.stations || []), { name, subtitle: subtitle || 'Custom Stream', url, custom: true }];
    saveConfigToCloud({ stations });
    $('station-modal').classList.remove('open');
    toast(t('toastStationAdded'));
  };

  // Tab 3: Adhan & Local Preview + Schedules
  document.querySelectorAll('#adhan-mode-seg .seg-btn').forEach((b) => {
    b.onclick = () => { renderAdhanModeUI(b.dataset.adhanMode); pushAdhanSettings(true); };
  });
  $('cfg-adhan-preset').onchange = (e) => {
    stopLocalPreview();
    const v = e.target.value;
    if (v && v !== '__custom__') { $('cfg-adhan-url').value = v; pushAdhanSettings(true); }
    else $('cfg-adhan-url').focus();
  };
  $('cfg-fajr-adhan-preset').onchange = (e) => {
    stopLocalPreview();
    const v = e.target.value;
    if (v === '__custom__') { $('fajr-url-wrap').classList.remove('hidden'); $('cfg-fajr-adhan-url').focus(); }
    else { $('fajr-url-wrap').classList.add('hidden'); $('cfg-fajr-adhan-url').value = v; pushAdhanSettings(true); }
  };
  $('btn-preview-adhan').onclick = () => {
    const url = $('cfg-adhan-url').value.trim() || $('cfg-adhan-preset').value || ADHAN_PRESETS[0].url;
    if (url && url !== '__custom__') toggleLocalPreview('adhan-main', url);
  };
  $('btn-preview-fajr').onclick = () => {
    const selVal = $('cfg-fajr-adhan-preset').value;
    const url = selVal === ''
      ? ($('cfg-adhan-url').value.trim() || ADHAN_PRESETS[0].url)
      : (selVal === '__custom__' ? $('cfg-fajr-adhan-url').value.trim() : selVal);
    if (url) toggleLocalPreview('adhan-fajr', url);
  };
  $('cfg-adhan-vol').oninput = () => updateRangeUI($('cfg-adhan-vol'), 'lbl-adhan-vol');
  $('cfg-fajr-adhan-vol').oninput = () => updateRangeUI($('cfg-fajr-adhan-vol'), 'lbl-fajr-adhan-vol');
  $('cfg-adhan-vol').onchange = () => pushAdhanSettings(true);
  $('cfg-fajr-adhan-vol').onchange = () => pushAdhanSettings(true);
  $('cfg-adhan-resume').onchange = () => pushAdhanSettings(true);
  $('cfg-pre-min').onchange = () => pushAdhanSettings(true);
  $('cfg-dur-min').onchange = () => pushAdhanSettings(true);
  $('btn-save-adhan').onclick = () => pushAdhanSettings(true);
  $('btn-test-adhan').onclick = () => triggerTestAdhan(1);
  $('btn-test-fajr-adhan').onclick = () => triggerTestAdhan(0);

  $('btn-add-sched').onclick = () => openScheduleModal(0);
  $('btn-days-all').onclick = () => setDaysMask(0x7F);
  $('btn-days-fri').onclick = () => setDaysMask(1 << 5);
  $('btn-save-sched').onclick = () => {
    const mask = getDaysMaskFromDOM();
    if (!mask) { toast('Select at least one day'); return; }
    const id = parseInt($('m-sched-id').value, 10);
    const rawSel = String($('m-station').value || 'st:0');
    const stations = [...(store.config.stations || [])];
    let stIdx = 0;
    let defaultLabel = 'Quran';

    if (rawSel.startsWith('lib:')) {
      const libItem = store.mp3Library.find((x) => x.id === rawSel.slice(4));
      if (!libItem) return;
      stIdx = stations.findIndex((s) => s.url === libItem.url);
      if (stIdx < 0) {
        if (stations.length >= 16) { toast('Max 16 stations reached'); return; }
        stations.push({ name: libItem.title, subtitle: formatLibrarySubtitle(libItem.reciter), url: libItem.url, custom: true });
        stIdx = stations.length - 1;
      }
      defaultLabel = libItem.title;
    } else {
      stIdx = parseInt(rawSel.replace(/^st:/, ''), 10) || 0;
      defaultLabel = stations[stIdx]?.name || 'Quran';
    }

    const list = [...(store.config.schedules || [])];
    const nextId = list.reduce((m, x) => Math.max(m, x.id || 0), 0) + 1;
    const item = {
      id: id || nextId,
      startTime: $('m-start').value,
      endTime: $('m-end').value,
      daysMask: mask,
      stationIndex: stIdx,
      label: $('m-label').value.trim() || defaultLabel,
      enabled: $('m-enabled').checked
    };
    const idx = list.findIndex((x) => x.id === item.id);
    if (idx >= 0) list[idx] = item; else list.push(item);
    saveConfigToCloud({ stations, schedules: list });
    $('sched-modal').classList.remove('open');
    toast(t('toastSavedSched'));
  };

  // Language & Theme (both Settings and Login screen)
  document.querySelectorAll('#lang-seg .seg-btn, .auth-lang-btn').forEach((b) => {
    b.onclick = () => { setLang(b.dataset.lang); refreshLanguageUI(); };
  });
  document.querySelectorAll('#theme-seg .seg-btn').forEach((b) => {
    b.onclick = () => applyTheme(b.dataset.themeVal);
  });

  $('btn-save-loc').onclick = () => {
    const found = findGovernorate($('cfg-city').value);
    const offsets = getActiveOffsets();
    saveLocalOffsets(offsets);
    saveConfigToCloud({
      city: found.id,
      latitude: found.lat,
      longitude: found.lng,
      tzOffset: 1,
      calcMethod: $('cfg-method').value,
      prayerOffsets: offsets
    });
    store.lastPrayerRowKey = '';
    renderPrayerHero(new Date());
    toast(t('toastSavedLoc'));
  };

  document.querySelectorAll('#boost-mode-seg .seg-btn').forEach((btn) => {
    btn.onclick = () => {
      const boostVal = parseFloat(btn.dataset.boost) || 1;
      renderBoostUI(boostVal);
      saveConfigToCloud({ volumeBoost: boostVal });
      sendControl({ action: 'boost', volumeBoost: boostVal });
      toast(t('toastBoostUpdated'));
    };
  });

  const pushVolumeRules = () => {
    saveConfigToCloud({
      softFajrEnabled: $('cfg-fajr-en').checked,
      softFajrVolume: parseInt($('cfg-fajr-vol').value, 10),
      daytimeEnabled: $('cfg-day-en').checked,
      daytimeVolume: parseInt($('cfg-day-vol').value, 10)
    });
    toast(t('toastVolRulesSynced'));
  };
  $('cfg-fajr-vol').oninput = () => updateRangeUI($('cfg-fajr-vol'), 'lbl-fajr-vol');
  $('cfg-day-vol').oninput = () => updateRangeUI($('cfg-day-vol'), 'lbl-day-vol');
  $('cfg-fajr-vol').onchange = pushVolumeRules;
  $('cfg-day-vol').onchange = pushVolumeRules;
  $('cfg-fajr-en').onchange = pushVolumeRules;
  $('cfg-day-en').onchange = pushVolumeRules;

  // OTA & YouTube Beta
  $('btn-cloud-ota').onclick = runCloudOtaUpload;
  $('btn-test-proxy').onclick = () => testProxyHealth();
  $('btn-save-proxy').onclick = async () => {
    const url = normalizeProxyUrl($('cfg-yt-proxy').value);
    if (url && !url.startsWith('http://') && !url.startsWith('https://')) {
      toast('URL must start with https:// or http://');
      return;
    }
    await saveConfigToCloud({ ytProxyUrl: url });
    updateProxyIndicators();
    toast(url ? t('toastProxySaved') : t('toastProxyCleared'));
    if (url) testProxyHealth(url);
  };

  let ytTimer = null;
  $('yt-url-input').oninput = () => {
    clearTimeout(ytTimer);
    ytTimer = setTimeout(() => fetchYouTubePreview($('yt-url-input').value), 350);
  };
  $('btn-yt-fetch').onclick = () => fetchYouTubePreview($('yt-url-input').value);
  $('btn-yt-play').onclick = () => { if (store.currentYtPreview) playYouTubeOnClock(store.currentYtPreview); };
  $('btn-yt-clear-hist').onclick = async () => {
    if (!store.ytHistory.length || !confirm(t('confirmClearYt'))) return;
    store.ytHistory = [];
    renderYtHistory();
    await writeYtHistory([]);
  };

  // Auth with persistent login & clean popup-blocked redirect message
  $('btn-google').onclick = async () => {
    const errEl = $('auth-err');
    errEl.textContent = '';
    try {
      await signInWithGoogle(() => {
        errEl.textContent = t('authPopupBlocked');
      });
    } catch (e) {
      if (e?.code !== 'auth/popup-closed-by-user') {
        errEl.textContent = e?.message || 'Sign-in failed';
      }
    }
  };
  checkRedirectResult((e) => {
    if (e?.code !== 'auth/popup-closed-by-user') {
      $('auth-err').textContent = e?.message || '';
    }
  });
  $('btn-signout').onclick = () => { stopLocalPreview(); signOutUser(); };
  $('btn-unauth-signout').onclick = () => signOutUser();
  $('btn-copy-uid').onclick = () => {
    const uid = auth.currentUser?.uid || '';
    if (uid && navigator.clipboard) {
      navigator.clipboard.writeText(uid);
      toast(t('toastCopiedUid'));
    }
  };
}

// ==================== REALTIME AUTH & STREAMS ====================
function startApp() {
  initStaticDOM();
  bindEvents();

  watchAuth((user) => {
    const splash = $('auth-splash');
    const authScreen = $('auth-screen');
    const unauthScreen = $('unauth-screen');
    const shell = $('app-shell');
    const bottomNav = $('bottom-nav');

    // Hide splash only once Firebase finishes resolving persisted auth state (zero login flash!)
    splash.classList.add('hidden');

    if (store.unsubStreams) { store.unsubStreams(); store.unsubStreams = null; }
    if (store.unsubMqtt) { store.unsubMqtt(); store.unsubMqtt = null; }
    mqttBridge.disconnect();

    const applyIncomingState = (val, source = 'rtdb') => {
      if (!val || typeof val !== 'object') return;
      if (source === 'lwt') {
        // Ignore LWT if we received a live MQTT state frame within the last 10s
        if (store.lastMqttRxAtMs > 0 && (Date.now() - store.lastMqttRxAtMs < 10000)) {
          return;
        }
        store.lastMqttRxAtMs = 0;
        store.deviceState = { ...store.deviceState, online: false, transport: 'mqtt' };
        renderState();
        return;
      }
      if (source === 'mqtt') {
        // Compute local freshness from wall clock ONLY if close to NTP, otherwise use arrival time
        const tsSec = Number(val.lastSeen || 0);
        const nowSec = Math.floor(Date.now() / 1000);
        const wallAge = tsSec > 0 ? Math.abs(nowSec - tsSec) : 0;
        store.lastMqttRxAtMs = Date.now();
        // If this is a very stale retained frame (>300s old and clock looks synced), mark older
        if (tsSec > 0 && wallAge > 300 && wallAge < 86400 * 30) {
          store.lastMqttRxAtMs = Date.now() - Math.min(wallAge, 300) * 1000;
        }
        const keptPrayers = Array.isArray(val.prayers) ? val.prayers : store.deviceState.prayers;
        store.deviceState = {
          ...store.deviceState,
          ...val,
          online: val.online !== false,
          transport: 'mqtt',
          prayers: keptPrayers
        };
      } else {
        const prevTs = Number(store.deviceState.lastSeen || 0);
        const nextTs = Number(val.lastSeen || 0);
        const mqttFresh = store.deviceState.transport === 'mqtt' &&
                          store.lastMqttRxAtMs > 0 &&
                          (Date.now() - store.lastMqttRxAtMs < 45000);
        if (mqttFresh || (store.deviceState.transport === 'mqtt' && nextTs > 0 && prevTs > nextTs)) {
          // Keep fresher MQTT state while preserving prayers[] / authMode from Firebase RTDB
          store.deviceState = {
            ...store.deviceState,
            prayers: Array.isArray(val.prayers) ? val.prayers : store.deviceState.prayers,
            authMode: val.authMode || store.deviceState.authMode,
            authError: val.authError ?? store.deviceState.authError,
            resetReason: val.resetReason || store.deviceState.resetReason,
            otaStatus: val.otaStatus || store.deviceState.otaStatus
          };
        } else {
          const keptPrayers = Array.isArray(val.prayers) ? val.prayers : store.deviceState.prayers;
          store.deviceState = {
            ...store.deviceState,
            ...val,
            prayers: keptPrayers
          };
        }
      }
      if (store.optimistic && isClockOnline()) {
        const stateTsMs = Number(store.deviceState.lastSeen || 0) * 1000;
        const confirmedPlay = store.optimistic.mode === 'connecting' && (store.deviceState.isPlaying || store.deviceState.buffering);
        const confirmedPause = store.optimistic.mode === 'stopping' && store.optimistic.isPaused && !!store.deviceState.isPaused && !store.deviceState.isPlaying;
        const confirmedStop = store.optimistic.mode === 'stopping' && !store.optimistic.isPaused && !store.deviceState.isPlaying && !store.deviceState.buffering;
        if ((stateTsMs >= store.optimistic.cmdAt - 2000 && (confirmedPlay || confirmedPause || confirmedStop)) ||
            (Date.now() - store.optimistic.cmdAt > 3500 && (confirmedPlay || confirmedPause || confirmedStop))) {
          store.optimistic = null;
        }
      }
      renderState();
    };

    if (user && isAuthorizedOwner(user)) {
      authScreen.classList.add('hidden');
      unauthScreen.classList.add('hidden');
      shell.classList.add('ready');
      bottomNav.classList.add('ready');

      $('user-name').textContent = user.displayName || 'Owner';
      $('user-email').textContent = user.email || '';
      $('user-uid').textContent = `UID: ${user.uid}`;
      if (user.photoURL) $('user-photo').src = user.photoURL;

      store.unsubMqtt = subscribeMqttConfig((mqttCfg) => {
        mqttBridge.connect(mqttCfg, {
          onState: (data, src) => applyIncomingState(data, src),
          onStatus: (st, err) => {
            store.mqttStatus = st;
            store.mqttError = err || '';
            renderTelemetry(store.deviceState, isClockOnline());
          }
        });
      });

      store.unsubStreams = subscribeDeviceStreams({
        onState: (val) => applyIncomingState(val || {}, 'rtdb'),
        onConfig: (val) => {
          if (!val) {
            saveConfigToCloud(DEFAULT_CONFIG);
            return;
          }
          store.config = {
            ...DEFAULT_CONFIG,
            ...val,
            prayerOffsets: Array.isArray(val.prayerOffsets) && val.prayerOffsets.length === 5
              ? normalizeOffsets(val.prayerOffsets)
              : loadLocalOffsets(),
            stations: Array.isArray(val.stations) && val.stations.length ? val.stations : DEFAULT_CONFIG.stations,
            schedules: Array.isArray(val.schedules) ? val.schedules : []
          };
          delete store.config.relayActiveLow;
          renderSchedules();
          hydrateSettings();
          renderState();
        },
        onYtHistory: (list) => {
          store.ytHistory = list;
          renderYtHistory();
        },
        onLibrary: (list) => {
          store.mp3Library = list;
          renderLibrary();
        }
      });
    } else if (user) {
      authScreen.classList.add('hidden');
      shell.classList.remove('ready');
      bottomNav.classList.remove('ready');
      $('unauth-email').textContent = user.email || user.displayName || 'Unknown';
      $('unauth-uid').textContent = user.uid;
      unauthScreen.classList.remove('hidden');
    } else {
      unauthScreen.classList.add('hidden');
      shell.classList.remove('ready');
      bottomNav.classList.remove('ready');
      authScreen.classList.remove('hidden');
    }
  });

  setInterval(() => {
    const now = new Date();
    const hms = now.toTimeString().slice(0, 8);
    $('live-clock').textContent = hms;
    const sbClk = $('sb-clock');
    if (sbClk) sbClk.textContent = hms.slice(0, 5);

    renderPrayerHero(now);
    tickSleepTimer();

    if (store.optimistic && Date.now() > store.optimistic.until) {
      store.optimistic = null;
      renderState();
    }

    const playingNow = isClockOnline() && !!store.deviceState.isPlaying && !store.optimistic;
    if (playingNow && !store.seekDragging) {
      if (!store.localIsLive && store.localDurationSec > 0) {
        if (store.localElapsedSec < store.localDurationSec) store.localElapsedSec++;
      } else {
        store.localElapsedSec++;
      }
      renderTimelineUI(true);
    }
  }, 1000);

  setInterval(updateStatusIndicators, 5000);
  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'visible') {
      tickSleepTimer();
      updateStatusIndicators();
    }
  });

  if ('serviceWorker' in navigator) {
    let swReloading = false;
    navigator.serviceWorker.addEventListener('controllerchange', () => {
      if (swReloading) return;
      swReloading = true;
      window.location.reload();
    });
    navigator.serviceWorker.register('/sw.js').then((reg) => {
      reg.update().catch(() => {});
    }).catch(() => {});
  }
}

startApp();
