// ============================================================================
// Smart Adhan & Quran — Firebase Auth/RTDB & Supabase Storage API Layer
// Preserves 100% of existing RTDB schemas, Owner Allowlist & Supabase bucket.
// Explicitly enforces browserLocalPersistence so users stay signed in!
// ============================================================================

import { initializeApp } from 'https://www.gstatic.com/firebasejs/11.1.0/firebase-app.js';
import {
  getAuth,
  GoogleAuthProvider,
  setPersistence,
  browserLocalPersistence,
  signInWithPopup,
  signInWithRedirect,
  getRedirectResult,
  onAuthStateChanged,
  signOut
} from 'https://www.gstatic.com/firebasejs/11.1.0/firebase-auth.js';
import {
  getDatabase,
  ref,
  set,
  onValue
} from 'https://www.gstatic.com/firebasejs/11.1.0/firebase-database.js';

const firebaseConfig = {
  apiKey: 'AIzaSyBoYNs3ImUxtyTuw9KaqWTKXMuhEz8Hez0',
  authDomain: 'smart-adhan-quran.firebaseapp.com',
  databaseURL: 'https://smart-adhan-quran-default-rtdb.europe-west1.firebasedatabase.app',
  projectId: 'smart-adhan-quran',
  storageBucket: 'smart-adhan-quran.firebasestorage.app',
  messagingSenderId: '925191978980',
  appId: '1:925191978980:web:ea6b217d69d3a021b6d1f1',
  measurementId: 'G-MFKCRDLN07'
};

const app = initializeApp(firebaseConfig);
export const auth = getAuth(app);
export const db = getDatabase(app);
const provider = new GoogleAuthProvider();
provider.setCustomParameters({ prompt: 'select_account' });

// Ensure persistent local login across reloads & mobile PWA launches
export const persistenceReady = setPersistence(auth, browserLocalPersistence).catch(() => {});

// Device RTDB root & Owner Allowlist (do NOT rename)
export const DEVICE_ROOT = 'devices/adhan-clock-1';
export const ALLOWED_OWNER_UIDS = ['y8BUSLk6XgUuQP6BrzXxCSgFCSm1'];

// Supabase Storage (public bucket "quran" — publishable anon key only)
export const SUPABASE_URL = 'https://yjigxngsjfksakpgnqgg.supabase.co';
export const SUPABASE_ANON_KEY = 'sb_publishable_SwB8tZL7T-MKhb16I4q4aA_9-zK5efn';
export const SUPABASE_BUCKET = 'quran';
export const SUPABASE_QUOTA_MB = 1024;

export const refs = {
  state:     ref(db, `${DEVICE_ROOT}/state`),
  control:   ref(db, `${DEVICE_ROOT}/control`),
  config:    ref(db, `${DEVICE_ROOT}/config`),
  ytHistory: ref(db, `${DEVICE_ROOT}/ytHistory`),
  library:   ref(db, `${DEVICE_ROOT}/library`),
  ota:       ref(db, `${DEVICE_ROOT}/ota`),
  mqtt:      ref(db, `${DEVICE_ROOT}/mqtt`)
};

export function isAuthorizedOwner(user) {
  return !!(user && ALLOWED_OWNER_UIDS.includes(user.uid));
}

export async function getOwnerIdToken() {
  const user = auth.currentUser;
  if (!isAuthorizedOwner(user)) {
    throw new Error('Unauthorized account');
  }
  return user.getIdToken(true);
}

export async function signInWithGoogle(onRedirecting = null) {
  await persistenceReady;
  try {
    await signInWithPopup(auth, provider);
  } catch (e) {
    if (
      e.code === 'auth/popup-blocked' ||
      e.code === 'auth/operation-not-supported-in-this-environment' ||
      e.code === 'auth/cancelled-popup-request'
    ) {
      if (onRedirecting) onRedirecting();
      await signInWithRedirect(auth, provider);
    } else {
      throw e;
    }
  }
}

export function checkRedirectResult(onError) {
  getRedirectResult(auth).catch((e) => {
    if (onError) onError(e);
  });
}

export function signOutUser() {
  return signOut(auth);
}

export function watchAuth(callback) {
  return onAuthStateChanged(auth, callback);
}

export function subscribeMqttConfig(onMqttConfig) {
  return onValue(refs.mqtt, (snap) => {
    if (onMqttConfig) onMqttConfig(snap.val() || null);
  });
}

// Subscribe to all device RTDB streams; returns an unsubscribe cleanup function
export function subscribeDeviceStreams({ onState, onConfig, onYtHistory, onLibrary }) {
  const unsubs = [
    onValue(refs.state, (snap) => onState && onState(snap.val() || {})),
    onValue(refs.config, (snap) => onConfig && onConfig(snap.val())),
    onValue(refs.ytHistory, (snap) => {
      const val = snap.val();
      const list = Array.isArray(val) ? val : (val ? Object.values(val) : []);
      if (onYtHistory) onYtHistory(list);
    }),
    onValue(refs.library, (snap) => {
      const val = snap.val();
      const list = Array.isArray(val) ? val : (val ? Object.values(val) : []);
      if (onLibrary) onLibrary(list);
    })
  ];
  return () => unsubs.forEach((fn) => fn && fn());
}

export async function writeControlCommand(payload, defaults = {}) {
  if (!isAuthorizedOwner(auth.currentUser)) {
    throw new Error('Unauthorized account');
  }
  await set(refs.control, {
    action: payload.action || 'play',
    stationIdx: payload.stationIdx ?? (defaults.stationIdx ?? 0),
    volume: payload.volume ?? (defaults.volume ?? 65),
    volumeBoost: typeof payload.volumeBoost === 'number' ? payload.volumeBoost : (defaults.volumeBoost ?? 1.5),
    prayerIdx: typeof payload.prayerIdx === 'number' ? payload.prayerIdx : 1,
    customUrl: payload.customUrl || '',
    customTitle: payload.customTitle || '',
    customSubtitle: payload.customSubtitle || '',
    durationSec: Number(payload.durationSec || 0),
    seekSec: typeof payload.seekSec === 'number' ? payload.seekSec : -1,
    seekPct: typeof payload.seekPct === 'number' ? payload.seekPct : -1,
    cmdId: Date.now()
  });
}

export async function writeConfig(fullConfig) {
  if (!isAuthorizedOwner(auth.currentUser)) {
    throw new Error('Unauthorized account');
  }
  const clean = { ...fullConfig };
  delete clean.relayActiveLow;
  await set(refs.config, { ...clean, updatedAt: Date.now() });
}

export async function writeLibrary(list) {
  if (!isAuthorizedOwner(auth.currentUser)) {
    throw new Error('Unauthorized account');
  }
  await set(refs.library, list);
}

export async function writeYtHistory(list) {
  if (!isAuthorizedOwner(auth.currentUser)) return;
  await set(refs.ytHistory, list);
}

export async function writeOtaCommand(otaPayload) {
  if (!isAuthorizedOwner(auth.currentUser)) {
    throw new Error('Unauthorized account');
  }
  await set(refs.ota, otaPayload);
}

export async function clearOtaCommand() {
  if (!isAuthorizedOwner(auth.currentUser)) {
    return;
  }
  await set(refs.ota, null);
}

// Supabase Storage: upload MP3 with real XHR progress
export function uploadMp3ToSupabase(file, storagePath, onProgress) {
  const uploadEndpoint = `${SUPABASE_URL}/storage/v1/object/${SUPABASE_BUCKET}/${storagePath}`;
  return new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', uploadEndpoint, true);
    xhr.setRequestHeader('apikey', SUPABASE_ANON_KEY);
    xhr.setRequestHeader('Authorization', `Bearer ${SUPABASE_ANON_KEY}`);
    xhr.setRequestHeader('Content-Type', 'audio/mpeg');
    xhr.setRequestHeader('x-upsert', 'true');
    xhr.timeout = 180000;

    xhr.upload.onprogress = (ev) => {
      if (ev.lengthComputable && onProgress) {
        onProgress(Math.round((ev.loaded / ev.total) * 100));
      }
    };
    xhr.onload = () => {
      if (xhr.status >= 200 && xhr.status < 300) {
        resolve(`${SUPABASE_URL}/storage/v1/object/public/${SUPABASE_BUCKET}/${storagePath}`);
      } else {
        let j = {};
        try { j = JSON.parse(xhr.responseText || '{}'); } catch (_) {}
        reject(new Error(j.message || j.error || `Upload failed (HTTP ${xhr.status})`));
      }
    };
    xhr.onerror = () => reject(new Error('Network error uploading to Supabase Storage'));
    xhr.ontimeout = () => reject(new Error('Upload timed out'));
    xhr.send(file);
  });
}

// Supabase Storage: delete MP3 cleanly — gracefully tolerates missing/404 objects so stale entries can always be deleted!
export async function deleteMp3FromSupabase(storagePath) {
  if (!storagePath) return { deleted: true, missing: true };
  try {
    const res = await fetch(`${SUPABASE_URL}/storage/v1/object/${SUPABASE_BUCKET}/${encodeURIComponent(storagePath)}`, {
      method: 'DELETE',
      headers: {
        apikey: SUPABASE_ANON_KEY,
        Authorization: `Bearer ${SUPABASE_ANON_KEY}`
      }
    });
    if (res.ok || res.status === 404 || res.status === 400) {
      return { deleted: true, status: res.status };
    }
    // Even if storage returns an error (e.g. already removed), log it so RTDB cleanup can proceed
    console.warn('Supabase delete status:', res.status);
    return { deleted: false, status: res.status };
  } catch (err) {
    console.warn('Supabase delete network warning:', err);
    return { deleted: false, error: err?.message };
  }
}
