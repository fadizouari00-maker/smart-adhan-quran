// ============================================================================
// Smart Adhan & Quran — Static Reference Data & Prayer Times Engine
// ============================================================================

export const GOVERNORATES = [
  { id: 'Tunis',      en: 'Tunis',      fr: 'Tunis',      ar: 'تونس',       lat: 36.8065, lng: 10.1815 },
  { id: 'Ariana',     en: 'Ariana',     fr: 'Ariana',     ar: 'أريانة',     lat: 36.8625, lng: 10.1956 },
  { id: 'Ben Arous',  en: 'Ben Arous',  fr: 'Ben Arous',  ar: 'بن عروس',    lat: 36.7531, lng: 10.2189 },
  { id: 'Manouba',    en: 'Manouba',    fr: 'La Manouba', ar: 'منوبة',      lat: 36.8101, lng: 10.0956 },
  { id: 'Nabeul',     en: 'Nabeul',     fr: 'Nabeul',     ar: 'نابل',       lat: 36.4561, lng: 10.7376 },
  { id: 'Zaghouan',   en: 'Zaghouan',   fr: 'Zaghouan',   ar: 'زغوان',      lat: 36.4029, lng: 10.1429 },
  { id: 'Bizerte',    en: 'Bizerte',    fr: 'Bizerte',    ar: 'بنزرت',      lat: 37.2746, lng: 9.8739  },
  { id: 'Beja',       en: 'Beja',       fr: 'Béja',       ar: 'باجة',       lat: 36.7256, lng: 9.1817  },
  { id: 'Jendouba',   en: 'Jendouba',   fr: 'Jendouba',   ar: 'جندوبة',     lat: 36.5011, lng: 8.7802  },
  { id: 'Kef',        en: 'El Kef',     fr: 'Le Kef',     ar: 'الكاف',      lat: 36.1742, lng: 8.7049  },
  { id: 'Siliana',    en: 'Siliana',    fr: 'Siliana',    ar: 'سليانة',     lat: 36.0849, lng: 9.3708  },
  { id: 'Sousse',     en: 'Sousse',     fr: 'Sousse',     ar: 'سوسة',       lat: 35.8256, lng: 10.6369 },
  { id: 'Monastir',   en: 'Monastir',   fr: 'Monastir',   ar: 'المنستير',   lat: 35.7643, lng: 10.8113 },
  { id: 'Mahdia',     en: 'Mahdia',     fr: 'Mahdia',     ar: 'المهدية',    lat: 35.5047, lng: 11.0622 },
  { id: 'Sfax',       en: 'Sfax',       fr: 'Sfax',       ar: 'صفاقس',      lat: 34.7406, lng: 10.7603 },
  { id: 'Kairouan',   en: 'Kairouan',   fr: 'Kairouan',   ar: 'القيروان',   lat: 35.6781, lng: 10.0963 },
  { id: 'Kasserine',  en: 'Kasserine',  fr: 'Kasserine',  ar: 'القصرين',    lat: 35.1676, lng: 8.8365  },
  { id: 'Sidi Bouzid',en: 'Sidi Bouzid',fr: 'Sidi Bouzid',ar: 'سيدي بوزيد', lat: 35.0382, lng: 9.4849  },
  { id: 'Gabes',      en: 'Gabes',      fr: 'Gabès',      ar: 'قابس',       lat: 33.8815, lng: 10.0982 },
  { id: 'Medenine',   en: 'Medenine',   fr: 'Médenine',   ar: 'مدنين',      lat: 33.3549, lng: 10.5055 },
  { id: 'Tataouine',  en: 'Tataouine',  fr: 'Tataouine',  ar: 'تطاوين',     lat: 32.9297, lng: 10.4518 },
  { id: 'Gafsa',      en: 'Gafsa',      fr: 'Gafsa',      ar: 'قفصة',       lat: 34.4250, lng: 8.7842  },
  { id: 'Tozeur',     en: 'Tozeur',     fr: 'Tozeur',     ar: 'توزر',       lat: 33.9197, lng: 8.1335  },
  { id: 'Kebili',     en: 'Kebili',     fr: 'Kébili',     ar: 'قبلي',       lat: 33.7044, lng: 8.9690  }
];

export const RECITERS = [
  { id: 0, name: 'Yasser Al-Dosari',      ar: 'ياسر الدوسري',         server: 'https://cdn.mp3quran.net/audio/yasser-dosari/r1/' },
  { id: 1, name: 'Mishary Alafasy',       ar: 'مشاري راشد العفاسي',   server: 'https://cdn.mp3quran.net/audio/mishary-alafasy/r1/' },
  { id: 2, name: 'Maher Al-Muaiqly',      ar: 'ماهر المعيقلي',        server: 'https://cdn.mp3quran.net/audio/maher-muaiqly/r1/' },
  { id: 3, name: 'Abdulrahman Al-Sudais', ar: 'عبد الرحمن السديس',    server: 'https://cdn.mp3quran.net/audio/abdulrahman-sudais/r1/' },
  { id: 4, name: 'Abdulbasit Abdulsamad', ar: 'عبد الباسط عبد الصمد', server: 'https://cdn.mp3quran.net/audio/abdulbasit-abdulsamad/r3/' }
];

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

export const ADHAN_PRESETS = [
  {
    url: 'https://cdn.aladhan.com/audio/adhans/a1.mp3',
    en: 'Makkah — Al-Haram Al-Makki',
    fr: 'La Mecque — Al-Haram Al-Makki',
    ar: 'مكة المكرمة — الحرم المكي'
  },
  {
    url: 'https://cdn.aladhan.com/audio/adhans/a2.mp3',
    en: 'Madinah — Al-Masjid An-Nabawi',
    fr: 'Médine — Mosquée du Prophète',
    ar: 'المدينة المنورة — المسجد النبوي'
  },
  {
    url: 'https://cdn.aladhan.com/audio/adhans/a3.mp3',
    en: 'Al-Aqsa — Jerusalem',
    fr: 'Al-Aqsa — Jérusalem',
    ar: 'المسجد الأقصى — القدس'
  },
  {
    url: 'https://cdn.aladhan.com/audio/adhans/a4.mp3',
    en: 'Mishary Rashid Alafasy',
    fr: 'Mishary Rashid Alafasy',
    ar: 'مشاري راشد العفاسي'
  },
  {
    url: 'https://cdn.aladhan.com/audio/adhans/a9.mp3',
    en: 'Fajr Adhan — Melodic',
    fr: 'Adhan Fajr — Mélodique',
    ar: 'أذان الفجر — ندي'
  },
  {
    url: 'https://www.islamcan.com/audio/adhan/azan1.mp3',
    en: 'Makkah Classic (Light 670 KB)',
    fr: 'La Mecque Classique (Léger)',
    ar: 'أذان مكة الكلاسيكي (خفيف)'
  }
];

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
  adhanUrl: 'https://cdn.aladhan.com/audio/adhans/a1.mp3',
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

// Astronomical Prayer Times Calculator (mirrors src/prayer_times.h)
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
