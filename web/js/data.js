// ============================================================================
// Smart Adhan & Quran — Reference Data, MP3Quran API v3 Catalog, Adhans & Artwork
// ============================================================================

export const GOVERNORATES = [
  { id: 'Tunis',       en: 'Tunis',       fr: 'Tunis',       ar: 'تونس',       lat: 36.8065, lng: 10.1815 },
  { id: 'Ariana',      en: 'Ariana',      fr: 'Ariana',      ar: 'أريانة',     lat: 36.8625, lng: 10.1956 },
  { id: 'Ben Arous',   en: 'Ben Arous',   fr: 'Ben Arous',   ar: 'بن عروس',    lat: 36.7531, lng: 10.2189 },
  { id: 'Manouba',     en: 'Manouba',     fr: 'La Manouba',  ar: 'منوبة',      lat: 36.8101, lng: 10.0956 },
  { id: 'Nabeul',      en: 'Nabeul',      fr: 'Nabeul',      ar: 'نابل',       lat: 36.4561, lng: 10.7376 },
  { id: 'Zaghouan',    en: 'Zaghouan',    fr: 'Zaghouan',    ar: 'زغوان',      lat: 36.4029, lng: 10.1429 },
  { id: 'Bizerte',     en: 'Bizerte',     fr: 'Bizerte',     ar: 'بنزرت',      lat: 37.2746, lng: 9.8739  },
  { id: 'Beja',        en: 'Beja',        fr: 'Béja',        ar: 'باجة',       lat: 36.7256, lng: 9.1817  },
  { id: 'Jendouba',    en: 'Jendouba',    fr: 'Jendouba',    ar: 'جندوبة',     lat: 36.5011, lng: 8.7802  },
  { id: 'Kef',         en: 'El Kef',      fr: 'Le Kef',      ar: 'الكاف',      lat: 36.1742, lng: 8.7049  },
  { id: 'Siliana',     en: 'Siliana',     fr: 'Siliana',     ar: 'سليانة',     lat: 36.0849, lng: 9.3708  },
  { id: 'Sousse',      en: 'Sousse',      fr: 'Sousse',      ar: 'سوسة',       lat: 35.8256, lng: 10.6369 },
  { id: 'Monastir',    en: 'Monastir',    fr: 'Monastir',    ar: 'المنستير',   lat: 35.7643, lng: 10.8113 },
  { id: 'Mahdia',      en: 'Mahdia',      fr: 'Mahdia',      ar: 'المهدية',    lat: 35.5047, lng: 11.0622 },
  { id: 'Sfax',        en: 'Sfax',        fr: 'Sfax',        ar: 'صفاقس',      lat: 34.7406, lng: 10.7603 },
  { id: 'Kairouan',    en: 'Kairouan',    fr: 'Kairouan',    ar: 'القيروان',   lat: 35.6781, lng: 10.0963 },
  { id: 'Kasserine',   en: 'Kasserine',   fr: 'Kasserine',   ar: 'القصرين',    lat: 35.1676, lng: 8.8365  },
  { id: 'Sidi Bouzid', en: 'Sidi Bouzid', fr: 'Sidi Bouzid', ar: 'سيدي بوزيد', lat: 35.0382, lng: 9.4849  },
  { id: 'Gabes',       en: 'Gabes',       fr: 'Gabès',       ar: 'قابس',       lat: 33.8815, lng: 10.0982 },
  { id: 'Medenine',    en: 'Medenine',    fr: 'Médenine',    ar: 'مدنين',      lat: 33.3549, lng: 10.5055 },
  { id: 'Tataouine',   en: 'Tataouine',   fr: 'Tataouine',   ar: 'تطاوين',     lat: 32.9297, lng: 10.4518 },
  { id: 'Gafsa',       en: 'Gafsa',       fr: 'Gafsa',       ar: 'قفصة',       lat: 34.4250, lng: 8.7842  },
  { id: 'Tozeur',      en: 'Tozeur',      fr: 'Tozeur',      ar: 'توزر',       lat: 33.9197, lng: 8.1335  },
  { id: 'Kebili',      en: 'Kebili',      fr: 'Kébili',      ar: 'قبلي',       lat: 33.7044, lng: 8.9690  }
];

export function normalizeServerUrl(url) {
  const s = String(url || '').trim();
  if (!s) return '';
  return s.endsWith('/') ? s : `${s}/`;
}

// Verified popular + Maghrebi Qaloon/Warsh curated reciters (instant offline fallback + pinned at top)
// Every server URL verified HTTP 200 audio/mpeg against MP3Quran API v3 CDN.
export const CURATED_RECITERS = [
  { key: '92:92',   reciterId: 92,  moshafId: 92,  pinned: true, name: 'Yasser Al-Dosari',             ar: 'ياسر الدوسري',             rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/yasser-dosari/r1/',        surahTotal: 114, surahSet: null },
  { key: '123:123', reciterId: 123, moshafId: 123, pinned: true, name: 'Mishary Rashid Alafasy',       ar: 'مشاري راشد العفاسي',       rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/mishary-alafasy/r1/',      surahTotal: 114, surahSet: null },
  { key: '102:102', reciterId: 102, moshafId: 102, pinned: true, name: 'Maher Al-Muaiqly',             ar: 'ماهر المعيقلي',            rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/maher-muaiqly/r1/',        surahTotal: 114, surahSet: null },
  { key: '54:54',   reciterId: 54,  moshafId: 54,  pinned: true, name: 'Abdulrahman Al-Sudais',        ar: 'عبدالرحمن السديس',         rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/abdulrahman-sudais/r1/',   surahTotal: 114, surahSet: null },
  { key: '31:31',   reciterId: 31,  moshafId: 31,  pinned: true, name: 'Saud Al-Shuraim',              ar: 'سعود الشريم',              rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/saud-shuraim/r1/',         surahTotal: 114, surahSet: null },
  { key: '51:53',   reciterId: 51,  moshafId: 53,  pinned: true, name: 'Abdulbasit Abdulsamad',        ar: 'عبدالباسط عبدالصمد',       rewaya: 'Hafs',   rewayaAr: 'حفص — مرتل',    server: 'https://cdn.mp3quran.net/audio/abdulbasit-abdulsamad/r3/',surahTotal: 114, surahSet: null },
  { key: '118:118', reciterId: 118, moshafId: 118, pinned: true, name: 'Mahmoud Khalil Al-Hussary',    ar: 'محمود خليل الحصري',        rewaya: 'Hafs',   rewayaAr: 'حفص — مرتل',    server: 'https://cdn.mp3quran.net/audio/mahmoud-husary/r1/',       surahTotal: 114, surahSet: null },
  { key: '118:270', reciterId: 118, moshafId: 270, pinned: true, name: 'Al-Hussary (Qaloon)',          ar: 'محمود الحصري (قالون)',      rewaya: 'Qaloon', rewayaAr: 'قالون عن نافع', server: 'https://cdn.mp3quran.net/audio/mahmoud-husary/r5/',       surahTotal: 114, surahSet: null },
  { key: '74:75',   reciterId: 74,  moshafId: 75,  pinned: true, name: 'Ali Al-Hudhaify (Qaloon)',     ar: 'علي الحذيفي (قالون)',       rewaya: 'Qaloon', rewayaAr: 'قالون عن نافع', server: 'https://cdn.mp3quran.net/audio/ali-hudhaifi/r2/',         surahTotal: 114, surahSet: null },
  { key: '201:199', reciterId: 201, moshafId: 199, pinned: true, name: 'Ahmed Al-Trabulsi (Qaloon)',   ar: 'أحمد الطرابلسي (قالون)',    rewaya: 'Qaloon', rewayaAr: 'قالون عن نافع', server: 'https://cdn.mp3quran.net/audio/ahmad-tarabulsi/r1/',      surahTotal: 114, surahSet: null },
  { key: '208:208', reciterId: 208, moshafId: 208, pinned: true, name: 'Addokali Al-Alim (Qaloon)',    ar: 'الدوكالي العالم (قالون)',   rewaya: 'Qaloon', rewayaAr: 'قالون عن نافع', server: 'https://cdn.mp3quran.net/audio/dokali-alim/r1/',          surahTotal: 114, surahSet: null },
  { key: '80:80',   reciterId: 80,  moshafId: 80,  pinned: true, name: 'Omar Al-Qazabri (Warsh)',      ar: 'عمر القزابري (ورش)',        rewaya: 'Warsh',  rewayaAr: 'ورش عن نافع',   server: 'https://cdn.mp3quran.net/audio/omar-kazabri/r1/',         surahTotal: 114, surahSet: null },
  { key: '16:16',   reciterId: 16,  moshafId: 16,  pinned: true, name: 'Al-Ayoun Al-Koushi (Warsh)',   ar: 'العيون الكوشي (ورش)',       rewaya: 'Warsh',  rewayaAr: 'ورش عن نافع',   server: 'https://cdn.mp3quran.net/audio/laayoun-kouchi/r1/',       surahTotal: 114, surahSet: null },
  { key: '14:14',   reciterId: 14,  moshafId: 14,  pinned: true, name: 'Yassin Al-Jazaery (Warsh)',    ar: 'القارئ ياسين (ورش)',        rewaya: 'Warsh',  rewayaAr: 'ورش عن نافع',   server: 'https://cdn.mp3quran.net/audio/yassen-jazairi/r1/',       surahTotal: 114, surahSet: null },
  { key: '118:120', reciterId: 118, moshafId: 120, pinned: true, name: 'Al-Hussary (Warsh)',           ar: 'محمود الحصري (ورش)',        rewaya: 'Warsh',  rewayaAr: 'ورش عن نافع',   server: 'https://cdn.mp3quran.net/audio/mahmoud-husary/r3/',       surahTotal: 114, surahSet: null },
  { key: '112:112', reciterId: 112, moshafId: 112, pinned: true, name: 'Muhammad Siddiq Al-Minshawi',  ar: 'محمد صديق المنشاوي',       rewaya: 'Hafs',   rewayaAr: 'حفص — مرتل',    server: 'https://cdn.mp3quran.net/audio/muhammad-minshawi/r1/',    surahTotal: 114, surahSet: null },
  { key: '30:30',   reciterId: 30,  moshafId: 30,  pinned: true, name: 'Saad Al-Ghamdi',               ar: 'سعد الغامدي',              rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/saad-ghamdi/r1/',          surahTotal: 114, surahSet: null },
  { key: '86:86',   reciterId: 86,  moshafId: 86,  pinned: true, name: 'Nasser Al-Qatami',             ar: 'ناصر القطامي',             rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/nasser-qatami/r1/',        surahTotal: 114, surahSet: null },
  { key: '81:81',   reciterId: 81,  moshafId: 81,  pinned: true, name: 'Fares Abbad',                  ar: 'فارس عباد',                rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/fares-abbad/r1/',          surahTotal: 114, surahSet: null },
  { key: '5:5',     reciterId: 5,   moshafId: 5,   pinned: true, name: 'Ahmed Al-Ajmi',                ar: 'أحمد بن علي العجمي',       rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/ahmad-ajmi/r1/',           surahTotal: 114, surahSet: null },
  { key: '20:20',   reciterId: 20,  moshafId: 20,  pinned: true, name: 'Khalid Al-Jaleel',             ar: 'خالد الجليل',              rewaya: 'Hafs',   rewayaAr: 'حفص عن عاصم',   server: 'https://cdn.mp3quran.net/audio/khalid-jalil/r1/',         surahTotal: 114, surahSet: null },
  {
    key: '253:253', reciterId: 253, moshafId: 253, pinned: true,
    name: 'Islam Sobhi', ar: 'إسلام صبحي', rewaya: 'Hafs', rewayaAr: 'حفص عن عاصم',
    server: 'https://cdn.mp3quran.net/audio/islam-sobhi/r1/', surahTotal: 109,
    surahSet: [1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,38,41,42,43,44,46,47,48,49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114]
  }
];

// Backward-compat alias
export const RECITERS = CURATED_RECITERS;

const RECITERS_CACHE_KEY = 'smart_adhan_mp3quran_reciters_v2';
const RADIOS_CACHE_KEY = 'smart_adhan_mp3quran_radios_v1';
const CACHE_TTL_MS = 24 * 60 * 60 * 1000; // 24 hours

function parseRewayaTag(moshafName = '') {
  const low = String(moshafName).toLowerCase();
  if (low.includes('qalon') || low.includes('qaloon') || moshafName.includes('قالون')) return { en: 'Qaloon', ar: 'قالون' };
  if (low.includes('warsh') || moshafName.includes('ورش')) return { en: 'Warsh', ar: 'ورش' };
  if (low.includes('mojawwad') || moshafName.includes('المجود')) return { en: 'Mujawwad', ar: 'مجود' };
  if (low.includes("mo'lim") || moshafName.includes('المعلم')) return { en: 'Muallim', ar: 'المعلم' };
  if (low.includes('dori') || moshafName.includes('الدوري')) return { en: 'Al-Douri', ar: 'الدوري' };
  if (low.includes('sho') || moshafName.includes('شعبة')) return { en: 'Shubah', ar: 'شعبة' };
  return { en: 'Hafs', ar: 'حفص' };
}

function parseSurahList(raw, total) {
  if (total >= 114) return null; // null = all 114 present
  const nums = String(raw || '')
    .split(',')
    .map((x) => parseInt(x.trim(), 10))
    .filter((n) => n >= 1 && n <= 114);
  return nums.length ? nums : null;
}

export function loadCachedReciters() {
  try {
    const raw = JSON.parse(localStorage.getItem(RECITERS_CACHE_KEY) || 'null');
    if (raw && Array.isArray(raw.items) && raw.items.length >= CURATED_RECITERS.length) {
      return { items: raw.items, fresh: (Date.now() - Number(raw.ts || 0)) < CACHE_TTL_MS };
    }
  } catch (_) {}
  return { items: CURATED_RECITERS, fresh: false };
}

export async function fetchRecitersCatalog(force = false) {
  const cached = loadCachedReciters();
  if (!force && cached.fresh && cached.items.length > CURATED_RECITERS.length) {
    return cached.items;
  }

  try {
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), 12000);
    const [arRes, enRes] = await Promise.all([
      fetch('https://www.mp3quran.net/api/v3/reciters?language=ar', { signal: ctrl.signal }).then((r) => (r.ok ? r.json() : null)).catch(() => null),
      fetch('https://www.mp3quran.net/api/v3/reciters?language=eng', { signal: ctrl.signal }).then((r) => (r.ok ? r.json() : null)).catch(() => null)
    ]);
    clearTimeout(timer);

    const arList = arRes?.reciters || [];
    const enList = enRes?.reciters || [];
    if (!arList.length && !enList.length) return cached.items;

    const enMap = new Map(enList.map((r) => [r.id, r]));
    const arMap = new Map(arList.map((r) => [r.id, r]));
    const allIds = new Set([...arMap.keys(), ...enMap.keys()]);

    const curatedKeys = new Set(CURATED_RECITERS.map((c) => c.key));
    const curatedServers = new Set(CURATED_RECITERS.map((c) => normalizeServerUrl(c.server)));

    const completeExtra = [];
    const partialExtra = [];

    for (const id of allIds) {
      const arR = arMap.get(id);
      const enR = enMap.get(id);
      const base = arR || enR;
      const moshafs = base.moshaf || [];
      const enMoshafs = enR?.moshaf || [];
      const arMoshafs = arR?.moshaf || [];

      for (const m of moshafs) {
        const srv = normalizeServerUrl(m.server);
        if (!srv || !srv.startsWith('http')) continue;
        const key = `${id}:${m.id}`;
        if (curatedKeys.has(key) || curatedServers.has(srv)) continue;

        const total = Number(m.surah_total || 0);
        if (total < 10) continue;

        const enM = enMoshafs.find((x) => x.id === m.id);
        const arM = arMoshafs.find((x) => x.id === m.id);
        const tag = parseRewayaTag(enM?.name || arM?.name || m.name || '');

        const entry = {
          key,
          reciterId: id,
          moshafId: m.id,
          pinned: false,
          name: enR?.name || arR?.name || 'Reciter',
          ar: arR?.name || enR?.name || 'قارئ',
          rewaya: tag.en,
          rewayaAr: tag.ar,
          server: srv,
          surahTotal: total,
          surahSet: parseSurahList(m.surah_list, total)
        };

        if (total === 114) completeExtra.push(entry);
        else partialExtra.push(entry);
      }
    }

    // Sort complete extra: Qaloon & Warsh first (popular in Tunisia/Maghreb), then alphabetical
    const riwayaRank = (r) => (r.rewaya === 'Qaloon' ? 0 : (r.rewaya === 'Warsh' ? 1 : 2));
    completeExtra.sort((a, b) => riwayaRank(a) - riwayaRank(b) || a.name.localeCompare(b.name));
    partialExtra.sort((a, b) => b.surahTotal - a.surahTotal || a.name.localeCompare(b.name));

    const merged = [...CURATED_RECITERS, ...completeExtra, ...partialExtra];
    try {
      localStorage.setItem(RECITERS_CACHE_KEY, JSON.stringify({ ts: Date.now(), items: merged }));
    } catch (_) {}
    return merged;
  } catch (_) {
    return cached.items;
  }
}

export function loadCachedRadios() {
  try {
    const raw = JSON.parse(localStorage.getItem(RADIOS_CACHE_KEY) || 'null');
    if (raw && Array.isArray(raw.items) && raw.items.length) {
      return { items: raw.items, fresh: (Date.now() - Number(raw.ts || 0)) < CACHE_TTL_MS };
    }
  } catch (_) {}
  return { items: [], fresh: false };
}

export async function fetchRadiosCatalog(force = false) {
  const cached = loadCachedRadios();
  if (!force && cached.fresh && cached.items.length) return cached.items;
  try {
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), 10000);
    const [arRes, enRes] = await Promise.all([
      fetch('https://www.mp3quran.net/api/v3/radios?language=ar', { signal: ctrl.signal }).then((r) => (r.ok ? r.json() : null)).catch(() => null),
      fetch('https://www.mp3quran.net/api/v3/radios?language=eng', { signal: ctrl.signal }).then((r) => (r.ok ? r.json() : null)).catch(() => null)
    ]);
    clearTimeout(timer);

    const arList = arRes?.radios || [];
    const enMap = new Map((enRes?.radios || []).map((r) => [r.id, r]));
    const items = arList
      .filter((r) => r.url && (r.url.startsWith('http://') || r.url.startsWith('https://')))
      .map((r) => ({
        id: r.id,
        ar: r.name,
        en: enMap.get(r.id)?.name || r.name,
        url: r.url
      }));

    if (items.length) {
      try { localStorage.setItem(RADIOS_CACHE_KEY, JSON.stringify({ ts: Date.now(), items })); } catch (_) {}
      return items;
    }
  } catch (_) {}
  return cached.items;
}

// 114 Surahs: [English, French, Arabic, Ayahs]
const SURAH_TUPLES = [
  ['Al-Fatihah',    'Al-Fatiha',      'الفاتحة',     7],
  ['Al-Baqarah',    'Al-Baqara',      'البقرة',      286],
  ['Ali Imran',     'Al-Imran',       'آل عمران',    200],
  ['An-Nisa',       'An-Nisa',        'النساء',      176],
  ['Al-Maidah',     'Al-Maida',       'المائدة',     120],
  ['Al-Anam',       'Al-Anam',        'الأنعام',     165],
  ['Al-Araf',       'Al-Araf',        'الأعراف',     206],
  ['Al-Anfal',      'Al-Anfal',       'الأنفال',     75],
  ['At-Tawbah',     'At-Tawba',       'التوبة',      129],
  ['Yunus',         'Yunus',          'يونس',        109],
  ['Hud',           'Hud',            'هود',         123],
  ['Yusuf',         'Yusuf',          'يوسف',        111],
  ['Ar-Rad',        'Ar-Rad',         'الرعد',       43],
  ['Ibrahim',       'Ibrahim',        'إبراهيم',     52],
  ['Al-Hijr',       'Al-Hijr',        'الحجر',       99],
  ['An-Nahl',       'An-Nahl',        'النحل',       128],
  ['Al-Isra',       'Al-Isra',        'الإسراء',     111],
  ['Al-Kahf',       'Al-Kahf',        'الكهف',       110],
  ['Maryam',        'Maryam',         'مريم',        98],
  ['Ta-Ha',         'Ta-Ha',          'طه',          135],
  ['Al-Anbiya',     'Al-Anbiya',      'الأنبياء',    112],
  ['Al-Hajj',       'Al-Hajj',        'الحج',        78],
  ['Al-Muminun',    'Al-Mouminoun',   'المؤمنون',    118],
  ['An-Nur',        'An-Nour',        'النور',       64],
  ['Al-Furqan',     'Al-Fourqane',    'الفرقان',     77],
  ['Ash-Shuara',    'Ach-Chouara',    'الشعراء',     227],
  ['An-Naml',       'An-Naml',        'النمل',       93],
  ['Al-Qasas',      'Al-Qasas',       'القصص',       88],
  ['Al-Ankabut',    'Al-Ankabout',    'العنكبوت',    69],
  ['Ar-Rum',        'Ar-Roum',        'الروم',       60],
  ['Luqman',        'Louqman',        'لقمان',       34],
  ['As-Sajdah',     'As-Sajda',       'السجدة',      30],
  ['Al-Ahzab',      'Al-Ahzab',       'الأحزاب',     73],
  ['Saba',          'Saba',           'سبأ',         54],
  ['Fatir',         'Fatir',          'فاطر',        45],
  ['Ya-Sin',        'Ya-Sin',         'يس',          83],
  ['As-Saffat',     'As-Saffat',      'الصافات',     182],
  ['Sad',           'Sad',            'ص',           88],
  ['Az-Zumar',      'Az-Zoumar',      'الزمر',       75],
  ['Ghafir',        'Ghafir',         'غافر',        85],
  ['Fussilat',      'Foussilat',      'فصلت',        54],
  ['Ash-Shura',     'Ach-Choura',     'الشورى',      53],
  ['Az-Zukhruf',    'Az-Zoukhrouf',   'الزخرف',      89],
  ['Ad-Dukhan',     'Ad-Doukhane',    'الدخان',      59],
  ['Al-Jathiyah',   'Al-Jathiya',     'الجاثية',     37],
  ['Al-Ahqaf',      'Al-Ahqaf',       'الأحقاف',     35],
  ['Muhammad',      'Muhammad',       'محمد',        38],
  ['Al-Fath',       'Al-Fath',        'الفتح',       29],
  ['Al-Hujurat',    'Al-Houjourat',   'الحجرات',     18],
  ['Qaf',           'Qaf',            'ق',           45],
  ['Adh-Dhariyat',  'Adh-Dhariyat',   'الذاريات',    60],
  ['At-Tur',        'At-Tour',        'الطور',       49],
  ['An-Najm',       'An-Najm',        'النجم',       62],
  ['Al-Qamar',      'Al-Qamar',       'القمر',       55],
  ['Ar-Rahman',     'Ar-Rahman',      'الرحمن',      78],
  ['Al-Waqiah',     'Al-Waqia',       'الواقعة',     96],
  ['Al-Hadid',      'Al-Hadid',       'الحديد',      29],
  ['Al-Mujadila',   'Al-Moujadala',   'المجادلة',    22],
  ['Al-Hashr',      'Al-Hachr',       'الحشر',       24],
  ['Al-Mumtahanah', 'Al-Moumtahana',  'الممتحنة',    13],
  ['As-Saff',       'As-Saff',        'الصف',        14],
  ['Al-Jumuah',     'Al-Joumoua',     'الجمعة',      11],
  ['Al-Munafiqun',  'Al-Mounafiqoun', 'المنافقون',   11],
  ['At-Taghabun',   'At-Taghaboun',   'التغابن',     18],
  ['At-Talaq',      'At-Talaq',       'الطلاق',      12],
  ['At-Tahrim',     'At-Tahrim',      'التحريم',     12],
  ['Al-Mulk',       'Al-Moulk',       'الملك',       30],
  ['Al-Qalam',      'Al-Qalam',       'القلم',       52],
  ['Al-Haqqah',     'Al-Haqqa',       'الحاقة',      52],
  ['Al-Maarij',     'Al-Maarij',      'المعارج',     44],
  ['Nuh',           'Nouh',           'نوح',         28],
  ['Al-Jinn',       'Al-Jinn',        'الجن',        28],
  ['Al-Muzzammil',  'Al-Mouzzammil',  'المزمل',      20],
  ['Al-Muddaththir','Al-Mouddaththir','المدثر',      56],
  ['Al-Qiyamah',    'Al-Qiyama',      'القيامة',     40],
  ['Al-Insan',      'Al-Insane',      'الإنسان',     31],
  ['Al-Mursalat',   'Al-Moursalat',   'المرسلات',    50],
  ['An-Naba',       'An-Naba',        'النبأ',       40],
  ['An-Naziat',     'An-Naziat',      'النازعات',    46],
  ['Abasa',         'Abasa',          'عبس',         42],
  ['At-Takwir',     'At-Takwir',      'التكوير',     29],
  ['Al-Infitar',    'Al-Infitar',     'الانفطار',    19],
  ['Al-Mutaffifin', 'Al-Moutaffifin', 'المطففين',    36],
  ['Al-Inshiqaq',   'Al-Inchiqaq',    'الانشقاق',    25],
  ['Al-Buruj',      'Al-Bourouj',     'البروج',      22],
  ['At-Tariq',      'At-Tariq',       'الطارق',      17],
  ['Al-Ala',        'Al-Ala',         'الأعلى',      19],
  ['Al-Ghashiyah',  'Al-Ghachiya',    'الغاشية',     26],
  ['Al-Fajr',       'Al-Fajr',        'الفجر',       30],
  ['Al-Balad',      'Al-Balad',       'البلد',       20],
  ['Ash-Shams',     'Ach-Chams',      'الشمس',       15],
  ['Al-Layl',       'Al-Layl',        'الليل',       21],
  ['Ad-Duha',       'Ad-Douha',       'الضحى',       11],
  ['Ash-Sharh',     'Ach-Charh',      'الشرح',       8],
  ['At-Tin',        'At-Tine',        'التين',       8],
  ['Al-Alaq',       'Al-Alaq',        'العلق',       19],
  ['Al-Qadr',       'Al-Qadr',        'القدر',       5],
  ['Al-Bayyinah',   'Al-Bayyina',     'البينة',      8],
  ['Az-Zalzalah',   'Az-Zalzala',     'الزلزلة',     8],
  ['Al-Adiyat',     'Al-Adiyat',      'العاديات',    11],
  ['Al-Qariah',     'Al-Qaria',       'القارعة',     11],
  ['At-Takathur',   'At-Takathour',   'التكاثر',     8],
  ['Al-Asr',        'Al-Asr',         'العصر',       3],
  ['Al-Humazah',    'Al-Houmaza',     'الهمزة',      9],
  ['Al-Fil',        'Al-Fil',         'الفيل',       5],
  ['Quraysh',       'Qouraych',       'قريش',        4],
  ['Al-Maun',       'Al-Maoun',       'الماعون',     7],
  ['Al-Kawthar',    'Al-Kawthar',     'الكوثر',      3],
  ['Al-Kafirun',    'Al-Kafiroun',    'الكافرون',    6],
  ['An-Nasr',       'An-Nasr',        'النصر',       3],
  ['Al-Masad',      'Al-Masad',       'المسد',       5],
  ['Al-Ikhlas',     'Al-Ikhlas',      'الإخلاص',     4],
  ['Al-Falaq',      'Al-Falaq',       'الفلق',       5],
  ['An-Nas',        'An-Nas',         'الناس',       6]
];

export const SURAHS = SURAH_TUPLES.map(([en, fr, ar, ayahs], idx) => ({
  num: idx + 1,
  pad: String(idx + 1).padStart(3, '0'),
  en,
  fr,
  ar,
  ayahs
}));

export const POPULAR_SURAHS = [1, 2, 18, 36, 55, 56, 67, 112];

// 12 Verified, Distinct, High-Quality Adhan Presets hosted on Supabase CDN
// Every preset is pre-optimized to ESP32-C3-native mono 64 kbps 44100 Hz MP3 (HTTP 206 Range, ~0.9-2.2 MB, 2.05s ring buffer headroom).
export const ADHAN_PRESETS = [
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/01-makkah-al-haram-al-makki.mp3',
    en: 'Makkah — Al-Haram Al-Makki',
    fr: 'La Mecque — Al-Haram Al-Makki',
    ar: 'مكة المكرمة — الحرم المكي',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/02-madinah-al-masjid-an-nabawi.mp3',
    en: 'Madinah — Al-Masjid An-Nabawi',
    fr: 'Médine — Mosquée du Prophète',
    ar: 'المدينة المنورة — المسجد النبوي',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/03-mishary-rashid-alafasy-http.mp3',
    en: 'Mishary Rashid Alafasy',
    fr: 'Mishary Rashid Alafasy',
    ar: 'مشاري راشد العفاسي',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/04-al-aqsa-jerusalem.mp3',
    en: 'Al-Aqsa — Jerusalem',
    fr: 'Al-Aqsa — Jérusalem',
    ar: 'المسجد الأقصى — القدس',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/05-nasser-al-qatami.mp3',
    en: 'Nasser Al-Qatami',
    fr: 'Nasser Al-Qatami',
    ar: 'ناصر القطامي',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/06-ahmad-al-nafees-http.mp3',
    en: 'Ahmad Al-Nafees',
    fr: 'Ahmad Al-Nafees',
    ar: 'أحمد النفيس',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/07-mansour-al-zahrani-http.mp3',
    en: 'Mansour Al-Zahrani',
    fr: 'Mansour Al-Zahrani',
    ar: 'منصور الزهراني',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/08-mokhtar-hadj-slimane-maghrebi.mp3',
    en: 'Mokhtar Hadj Slimane (Maghrebi)',
    fr: 'Mokhtar Hadj Slimane (Maghrébin)',
    ar: 'مختار الحاج سليمان (مغاربي)',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/09-hafiz-mustafa-ozcan-istanbul-http.mp3',
    en: 'Hafiz Mustafa Özcan (Istanbul)',
    fr: 'Hafiz Mustafa Özcan (Istanbul)',
    ar: 'حافظ مصطفى أوزجان (إسطنبول)',
    fajr: false
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/10-fajr-mishary-rashid-alafasy.mp3',
    en: 'Fajr — Mishary Rashid Alafasy',
    fr: 'Fajr — Mishary Rashid Alafasy',
    ar: 'أذان الفجر — مشاري العفاسي',
    fajr: true
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/11-fajr-classic-melodic-light.mp3',
    en: 'Fajr — Classic Melodic',
    fr: 'Fajr — Classique Mélodique',
    ar: 'أذان الفجر — كلاسيكي',
    fajr: true
  },
  {
    url: 'https://yjigxngsjfksakpgnqgg.supabase.co/storage/v1/object/public/quran/adhans/12-makkah-classic-light-670-kb.mp3',
    en: 'Makkah Classic',
    fr: 'La Mecque Classique',
    ar: 'مكة الكلاسيكي',
    fajr: false
  }
];

export function toBrowserPreviewUrl(url) {
  const s = String(url || '').trim();
  if (s.startsWith('http://cdn.aladhan.com/') || s.startsWith('http://media.islamway.net/')) {
    return 'https://' + s.slice(7);
  }
  return s;
}

// My MP3 Library Categories + Rich Islamic Geometric SVG Artwork Covers
export const LIBRARY_CATEGORIES = [
  { id: 'quran',   en: 'Quran',   fr: 'Coran',   ar: 'قرآن',   c1: '#0D5C48', c2: '#072B22', accent: '#E8C65B' },
  { id: 'adhan',   en: 'Adhan',   fr: 'Adhan',   ar: 'أذان',   c1: '#9C7016', c2: '#3D2A07', accent: '#FCE38A' },
  { id: 'dua',     en: 'Dua',     fr: 'Douaa',   ar: 'دعاء',   c1: '#115E72', c2: '#092B36', accent: '#7DD3FC' },
  { id: 'adhkar',  en: 'Adhkar',  fr: 'Adhkar',  ar: 'أذكار',  c1: '#1E5245', c2: '#0B241E', accent: '#6EE7B7' },
  { id: 'roqya',   en: 'Roqya',   fr: 'Roqya',   ar: 'رقية',   c1: '#3730A3', c2: '#171547', accent: '#C4B5FD' },
  { id: 'lecture', en: 'Lecture', fr: 'Cours',   ar: 'دروس',   c1: '#7C4A22', c2: '#331D0B', accent: '#FDBA74' },
  { id: 'nasheed', en: 'Nasheed', fr: 'Nachid',  ar: 'أناشيد', c1: '#7A2848', c2: '#330E1D', accent: '#F9A8D4' }
];

export function inferLibraryCategory(item) {
  if (item?.category && LIBRARY_CATEGORIES.some((c) => c.id === item.category)) {
    return item.category;
  }
  const hay = `${item?.title || ''} ${item?.reciter || ''}`.toLowerCase();
  if (/adhan|azan|أذان|اذان/.test(hay)) return 'adhan';
  if (/roqya|ruqyah|رقية/.test(hay)) return 'roqya';
  if (/adhkar|azkar|sabah|massa|أذكار|اذكار/.test(hay)) return 'adhkar';
  if (/dua|douaa|دعاء/.test(hay)) return 'dua';
  if (/lecture|dars|khutba|cours|درس|خطبة|محاضرة/.test(hay)) return 'lecture';
  if (/nasheed|nachid|نشيد|أناشيد/.test(hay)) return 'nasheed';
  return 'quran';
}

export function renderCategoryCoverSvg(categoryId) {
  const cat = LIBRARY_CATEGORIES.find((c) => c.id === categoryId) || LIBRARY_CATEGORIES[0];
  const uid = `g_${cat.id}`;
  const glyphs = {
    quran: '<path d="M24 15c-4-2.4-9.5-2.8-13-1.4v14.8c3.5-1.4 9-1 13 1.6 4-2.6 9.5-3 13-1.6V13.6c-3.5-1.4-9-1-13 1.4z" fill="none" stroke="currentColor" stroke-width="1.8"/><line x1="24" y1="15" x2="24" y2="30" stroke="currentColor" stroke-width="1.6"/>',
    adhan: '<path d="M24 11c-3.2 2.4-5.5 5.4-5.5 8.8h11c0-3.4-2.3-6.4-5.5-8.8z" fill="none" stroke="currentColor" stroke-width="1.8"/><path d="M16 20v12h16V20M21 32v-4a3 3 0 0 1 6 0v4" fill="none" stroke="currentColor" stroke-width="1.8"/>',
    dua: '<path d="M27.5 13.5a8.5 8.5 0 1 0 3.5 16.2 7 7 0 1 1-3.5-16.2z" fill="currentColor" opacity="0.9"/><circle cx="31" cy="16" r="1.4" fill="currentColor"/>',
    adhkar: '<circle cx="24" cy="24" r="9" fill="none" stroke="currentColor" stroke-width="1.7" stroke-dasharray="2.5 3"/><circle cx="24" cy="24" r="3.2" fill="currentColor"/>',
    roqya: '<path d="M24 11l9 4v7c0 5.5-3.8 9.7-9 11.5-5.2-1.8-9-6-9-11.5v-7l9-4z" fill="none" stroke="currentColor" stroke-width="1.8"/><path d="M24 17v10M19 22h10" stroke="currentColor" stroke-width="1.7" stroke-linecap="round"/>',
    lecture: '<rect x="19" y="12" width="10" height="14" rx="5" fill="none" stroke="currentColor" stroke-width="1.8"/><path d="M15 23a9 9 0 0 0 18 0M24 32v4M20 36h8" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/>',
    nasheed: '<path d="M18 30V16l14-2.5v13.5" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/><circle cx="15.5" cy="30.5" r="2.8" fill="currentColor"/><circle cx="29.5" cy="27.5" r="2.8" fill="currentColor"/>'
  };
  return `
    <svg class="lib-art-svg" viewBox="0 0 48 48" xmlns="http://www.w3.org/2000/svg" aria-hidden="true" style="color:${cat.accent}">
      <defs>
        <linearGradient id="${uid}" x1="0" y1="0" x2="1" y2="1">
          <stop offset="0%" stop-color="${cat.c1}"/>
          <stop offset="100%" stop-color="${cat.c2}"/>
        </linearGradient>
      </defs>
      <rect width="48" height="48" rx="12" fill="url(#${uid})"/>
      <path d="M24 3l4.5 10.5L39 18l-10.5 4.5L24 33l-4.5-10.5L9 18l10.5-4.5z" fill="none" stroke="${cat.accent}" stroke-width="0.6" opacity="0.22"/>
      <rect x="4" y="4" width="40" height="40" rx="9" fill="none" stroke="${cat.accent}" stroke-width="0.7" opacity="0.25"/>
      ${glyphs[cat.id] || glyphs.quran}
    </svg>`;
}

export const CALC_METHODS = [
  { id: 'TUNISIA', en: 'Tunisia (18° / 18°)',     fr: 'Tunisie (18° / 18°)',     ar: 'تونس (18° / 18°)' },
  { id: 'MWL',     en: 'MWL (18° / 17°)',         fr: 'Ligue Islamique (18°/17°)', ar: 'رابطة العالم الإسلامي' },
  { id: 'EGYPT',   en: 'Egypt (19.5° / 17.5°)',   fr: 'Égypte (19.5° / 17.5°)',  ar: 'الهيئة المصرية' },
  { id: 'ISNA',    en: 'ISNA (15° / 15°)',        fr: 'ISNA (15° / 15°)',        ar: 'أمريكا الشمالية (ISNA)' },
  { id: 'MAKKAH',  en: 'Umm Al-Qura (Makkah)',    fr: 'Oumm Al-Qoura (Mecque)',  ar: 'أم القرى (مكة)' }
];

export const PRAYER_KEYS = ['Fajr', 'Dhuhr', 'Asr', 'Maghrib', 'Isha'];

export const DEFAULT_CONFIG = {
  city: 'Tunis',
  latitude: 36.8065,
  longitude: 10.1815,
  tzOffset: 1,
  calcMethod: 'TUNISIA',
  prayerOffsets: [0, 0, 0, 0, 0],
  adhanMode: 'play',
  adhanAutoPause: true,
  adhanUrl: 'http://cdn.aladhan.com/audio/adhans/a4.mp3',
  fajrAdhanUrl: '',
  adhanVolume: 80,
  fajrAdhanVolume: 55,
  resumeAfterAdhan: true,
  prePauseMin: 1,
  pauseDurationMin: 10,
  autoNextMode: 'next',
  volume: 65,
  volumeBoost: 1,
  softFajrEnabled: true,
  softFajrVolume: 30,
  daytimeEnabled: true,
  daytimeVolume: 70,
  ytProxyUrl: '',
  stations: [
    { name: 'Yasser Al-Dosari',  subtitle: 'Quran Radio Live',      url: 'https://backup.qurango.net/radio/yasser_aldosari',        custom: false },
    { name: "Idha'at Al-Quran",  subtitle: 'Direct HTTP Live',      url: 'http://stream.radiojar.com/8s5u5tpdtwzuv',                custom: false },
    { name: 'Mishary Alafasy',   subtitle: 'Quran Radio Live',      url: 'https://backup.qurango.net/radio/mishary_alafasi',        custom: false },
    { name: 'Maher Al-Muaiqly',  subtitle: 'Quran Radio Live',      url: 'https://backup.qurango.net/radio/maher',                  custom: false },
    { name: 'Al-Sudais',         subtitle: 'Quran Radio Live',      url: 'https://backup.qurango.net/radio/abdulrahman_alsudaes',   custom: false },
    { name: 'Abdulbasit',        subtitle: 'Murattal Radio Live',   url: 'https://backup.qurango.net/radio/abdulbasit_abdulsamad',  custom: false },
    { name: 'Surah Al-Kahf',     subtitle: 'Yasser Al-Dosari',      url: 'https://cdn.mp3quran.net/audio/yasser-dosari/r1/018.mp3', custom: false },
    { name: 'Morning Adhkar',    subtitle: 'Adhkar Al-Sabah Radio', url: 'https://backup.qurango.net/radio/athkar_sabah',           custom: false }
  ],
  schedules: [
    { id: 1, startTime: '07:00', endTime: '10:00', daysMask: 0x7F,     stationIndex: 0, label: 'Yasser Al-Dosari', enabled: true },
    { id: 2, startTime: '09:00', endTime: '11:00', daysMask: (1 << 5), stationIndex: 6, label: 'Surah Al-Kahf',    enabled: true },
    { id: 3, startTime: '05:30', endTime: '06:00', daysMask: 0x7F,     stationIndex: 7, label: 'Morning Adhkar',   enabled: false }
  ]
};

export function findGovernorate(cityName) {
  const norm = String(cityName || '').trim().toLowerCase();
  return GOVERNORATES.find(
    (g) => g.id.toLowerCase() === norm || g.en.toLowerCase() === norm || g.fr.toLowerCase() === norm || g.ar === cityName
  ) || GOVERNORATES[0];
}

export function normalizeOffsets(raw) {
  if (!Array.isArray(raw) || raw.length !== 5) return [0, 0, 0, 0, 0];
  return raw.map((v) => Math.max(-2, Math.min(2, Math.round(Number(v) || 0))));
}

export function parseHHMMToMin(str) {
  const m = String(str || '').match(/^(\d{1,2}):(\d{2})$/);
  if (!m) return -1;
  const hh = parseInt(m[1], 10);
  const mm = parseInt(m[2], 10);
  if (hh < 0 || hh > 23 || mm < 0 || mm > 59) return -1;
  return hh * 60 + mm;
}

export function formatMinutesHHMM(mins) {
  const m = ((Math.round(mins) % 1440) + 1440) % 1440;
  return `${String(Math.floor(m / 60)).padStart(2, '0')}:${String(m % 60).padStart(2, '0')}`;
}

export function applyOffsetsToPrayers(prayers, offsets) {
  const off = normalizeOffsets(offsets);
  return prayers.map((p, i) => {
    const adjusted = ((p.minutes + off[i]) % 1440 + 1440) % 1440;
    return {
      key: PRAYER_KEYS[i] || p.name,
      name: p.name,
      minutes: adjusted,
      time: formatMinutesHHMM(adjusted),
      offset: off[i]
    };
  });
}

export function computePrayerTimesLocal(date, lat, lng, tzOffset, method) {
  const dtr = (d) => (d * Math.PI) / 180;
  const rtd = (r) => (r * 180) / Math.PI;
  const dsin = (d) => Math.sin(dtr(d));
  const dcos = (d) => Math.cos(dtr(d));
  const dtan = (d) => Math.tan(dtr(d));
  const darcsin = (x) => rtd(Math.asin(Math.max(-1, Math.min(1, x))));
  const darccos = (x) => rtd(Math.acos(Math.max(-1, Math.min(1, x))));
  const darctan2 = (y, x) => rtd(Math.atan2(y, x));
  const darccot = (x) => rtd(Math.atan(1 / x));
  const fixAngle = (a) => ((a % 360) + 360) % 360;
  const fixHour = (h) => ((h % 24) + 24) % 24;

  let y = date.getFullYear();
  let m = date.getMonth() + 1;
  const d = date.getDate();
  if (m <= 2) { y -= 1; m += 12; }
  const A = Math.floor(y / 100);
  const B = 2 - A + Math.floor(A / 4);
  const jDate = Math.floor(365.25 * (y + 4716)) + Math.floor(30.6001 * (m + 1)) + d + B - 1524.5 - lng / (15 * 24);

  const sunPos = (jd) => {
    const D = jd - 2451545.0;
    const g = fixAngle(357.529 + 0.98560028 * D);
    const q = fixAngle(280.459 + 0.98564736 * D);
    const L = fixAngle(q + 1.915 * dsin(g) + 0.020 * dsin(2 * g));
    const e = 23.439 - 0.00000036 * D;
    const RA = darctan2(dcos(e) * dsin(L), dcos(L)) / 15;
    return { eqt: q / 15 - fixHour(RA), decl: darcsin(dsin(e) * dsin(L)) };
  };
  const midDay = (jd) => fixHour(12 - sunPos(jd).eqt);
  const sunAngleTime = (jd, angle, ccw) => {
    const sp = sunPos(jd);
    const noon = fixHour(12 - sp.eqt);
    const t = darccos((-dsin(angle) - dsin(sp.decl) * dsin(lat)) / (dcos(sp.decl) * dcos(lat))) / 15;
    return noon + (ccw ? -t : t);
  };
  const asrTime = (jd, factor) => {
    const sp = sunPos(jd);
    const angle = -darccot(factor + dtan(Math.abs(lat - sp.decl)));
    return sunAngleTime(jd, angle, false);
  };

  let fajrAngle = 18.0;
  let ishaAngle = 18.0;
  let ishaIsMinutes = false;
  let ishaMinutes = 90.0;
  if (method === 'MWL') { fajrAngle = 18.0; ishaAngle = 17.0; }
  else if (method === 'EGYPT') { fajrAngle = 19.5; ishaAngle = 17.5; }
  else if (method === 'ISNA') { fajrAngle = 15.0; ishaAngle = 15.0; }
  else if (method === 'MAKKAH') { fajrAngle = 18.5; ishaIsMinutes = true; ishaMinutes = 90.0; }

  let tFajr = 5 / 24;
  let tDhuhr = 12 / 24;
  let tAsr = 13 / 24;
  let tMaghrib = 18 / 24;
  let tIsha = 18 / 24;
  for (let i = 0; i < 2; i++) {
    const fH = sunAngleTime(jDate + tFajr, fajrAngle, true);
    const dH = midDay(jDate + tDhuhr);
    const aH = asrTime(jDate + tAsr, 1.0);
    const mH = sunAngleTime(jDate + tMaghrib, 0.833, false);
    const iH = ishaIsMinutes ? (mH + ishaMinutes / 60) : sunAngleTime(jDate + tIsha, ishaAngle, false);
    tFajr = fH / 24;
    tDhuhr = dH / 24;
    tAsr = aH / 24;
    tMaghrib = mH / 24;
    tIsha = iH / 24;
  }

  const adjust = tzOffset - lng / 15;
  const hours = [
    fixHour(tFajr * 24 + adjust),
    fixHour(tDhuhr * 24 + adjust) + 2 / 60,
    fixHour(tAsr * 24 + adjust),
    fixHour(tMaghrib * 24 + adjust) + 1 / 60,
    fixHour(tIsha * 24 + adjust)
  ];

  return hours.map((h, i) => {
    const mins = ((Math.round(h * 60) % 1440) + 1440) % 1440;
    return {
      key: PRAYER_KEYS[i],
      name: PRAYER_KEYS[i],
      time: formatMinutesHHMM(mins),
      minutes: mins
    };
  });
}

export function computeNextPrayerFromList(prayers, nowDate = new Date()) {
  const nowSec = nowDate.getHours() * 3600 + nowDate.getMinutes() * 60 + nowDate.getSeconds();
  for (let i = 0; i < prayers.length; i++) {
    const pSec = prayers[i].minutes * 60;
    if (pSec > nowSec) {
      return {
        nextIdx: i,
        nextKey: prayers[i].key || PRAYER_KEYS[i],
        nextName: prayers[i].name,
        nextTime: prayers[i].time,
        countdownSec: pSec - nowSec
      };
    }
  }
  const fajrSec = prayers[0].minutes * 60;
  return {
    nextIdx: 0,
    nextKey: prayers[0].key || PRAYER_KEYS[0],
    nextName: prayers[0].name,
    nextTime: prayers[0].time,
    countdownSec: (86400 - nowSec) + fajrSec
  };
}
