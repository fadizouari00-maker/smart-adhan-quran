// ============================================================================
// Smart Adhan & Quran — Full Trilingual i18n (Arabic RTL, French, English)
// ============================================================================

import { GOVERNORATES, RECITERS, SURAHS, ADHAN_PRESETS, CALC_METHODS, LIBRARY_CATEGORIES } from './data.js';

const STORAGE_KEY = 'smart_adhan_lang';

const DICT = {
  en: {
    brand: 'Smart Adhan',
    brandFull: 'Smart Adhan & Quran',
    cloudController: 'Smart Home Quran & Adhan',

    // Splash & Auth
    splashLoading: 'Restoring your session...',
    authWelcome: 'Welcome Back',
    authSubtitle: 'Control your home Adhan speaker, 200+ Quran reciters, live radios, and personal MP3 library from anywhere.',
    signInGoogle: 'Continue with Google',
    authStaySigned: 'Stays signed in on this device',
    authPopupBlocked: 'Popup was blocked — redirecting to Google sign-in...',
    unauthTitle: 'Private Station',
    unauthSubtitle: 'This Smart Adhan station is locked to its owner\'s Google account.',
    signedInAs: 'Signed in as',
    signOutSwitch: 'Sign Out & Switch Account',

    // Navigation (4 clean tabs)
    navHome: 'Home',
    navAudio: 'Quran & Audio',
    navAdhan: 'Adhan & Schedule',
    navSettings: 'Settings',

    // Status
    statusOnline: 'Online',
    statusSyncing: 'Syncing',
    statusOffline: 'Offline',
    statusWaiting: 'Connecting',
    viewTelemetry: 'Open Telemetry',

    // Prayer Hero
    nextPrayer: 'Next Prayer',
    adhanPlaying: 'Adhan Playing',
    adhanPaused: 'Adhan Pause',
    prayers: { Fajr: 'Fajr', Dhuhr: 'Dhuhr', Asr: 'Asr', Maghrib: 'Maghrib', Isha: 'Isha' },
    daysShort: ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'],
    everyDay: 'Every day',
    fridayOnly: 'Friday',
    noDays: 'No days',

    // Now Playing
    nowPlaying: 'Now Playing',
    pausedState: 'Paused',
    readyIdle: 'Ready',
    connecting: 'Connecting...',
    stopping: 'Stopping...',
    pausing: 'Pausing...',
    resuming: 'Resuming...',
    buffering: 'Buffering...',
    playAll: 'Play All',
    skipBack15: '-15s',
    skipFwd15: '+15s',
    clockOfflineState: 'Clock Offline',
    liveBadge: 'LIVE',
    switchSource: 'Switch',
    autoNext: 'Auto-Next',
    repeatOne: 'Repeat 1',
    autoOff: 'Auto: Off',
    sleepTimer: 'Sleep',
    sleepOff: 'Off',
    sleepEndTrack: 'End of Surah',
    sleepTitle: 'Sleep Timer',
    sleepDesc: 'Automatically stops playback on the clock when the timer completes.',
    sleepActiveToast: 'Sleep timer set',
    sleepStoppedToast: 'Sleep timer finished — playback stopped',
    sleepCancelledToast: 'Sleep timer cancelled',

    // Favorites & Library Shelf (Home)
    homeShelfTitle: 'Favorites & My Library',
    uploadMp3: 'Upload MP3',
    seeAll: 'See all',
    emptyShelfTitle: 'Star a Surah or upload your first MP3',
    emptyShelfSub: 'Tap here to upload Quran recitations or adhkar directly to your clock.',
    uploadedMp3: 'Uploaded MP3',
    favoriteSurah: 'Favorite Surah',
    favoriteStation: 'Favorite Radio',

    // Tab 2: Quran & Audio
    audioTitle: 'Quran & Audio',
    audioSub: 'All 114 Surahs from MP3Quran reciters, live radios, and your cloud MP3s',
    segSurahs: '114 Surahs',
    segRadios: 'Live Radios',
    segLibrary: 'My MP3s',
    reciterLabel: 'Reciter',
    changeReciter: 'Change Reciter',
    reciterPickerTitle: 'Choose Reciter',
    searchReciterPlaceholder: 'Search 200+ reciters (e.g. Qaloon, Warsh, Sudais, Hussary)...',
    pinnedReciters: 'Popular & Maghrebi (Qaloon / Warsh)',
    allReciters: 'All Complete Reciters',
    partialReciters: 'Partial Collections',
    surahsCount: 'Surahs',
    searchSurahPlaceholder: 'Search Surah by name or number...',
    favoritesPinned: 'Pinned Favorites',
    allSurahs: 'Available Surahs',
    noMatchingSurah: 'No matching Surah found',
    surahWord: 'Surah',
    ayahsUnit: 'verses',
    addCustomStream: 'Add Custom Stream',
    mp3QuranRadiosTitle: 'Explore MP3Quran Live Radios',
    searchRadioPlaceholder: 'Search live Quran radios...',
    saveToMyStations: 'Save',
    playingTag: 'Playing',
    connectingTag: 'Connecting',
    storageBucket: 'Cloud Storage (quran)',
    uploadFromDevice: 'Choose MP3 file (max 50 MB)',
    categoryLabel: 'Category',
    allCategories: 'All',
    trackTitleOpt: 'Track Title (optional)',
    reciterOpt: 'Reciter / Description (optional)',
    uploadToLibrary: 'Upload MP3 to Library',
    savedTracks: 'Saved Tracks',
    noTracksYet: 'Upload your favorite Quran recitations, Adhans, or adhkar MP3s for 1-tap play & scheduling.',
    noTracksInCategory: 'No tracks in this category yet.',
    playBtn: 'Play',
    previewLocal: 'Preview on phone',
    stopPreview: 'Stop preview',
    renameBtn: 'Edit',
    deleteBtn: 'Delete',
    deleteTrackTitle: 'Delete MP3 Track?',
    deleteTrackDesc: 'This permanently deletes the MP3 from cloud storage and your library.',
    deleteConfirmBtn: 'Delete Permanently',

    // Tab 3: Adhan & Schedule
    adhanScheduleTitle: 'Adhan & Schedule',
    adhanScheduleSub: 'Automatic prayer Adhan playback and daily Quran routines',
    adhanPlayerTitle: 'Built-In Adhan Player',
    modePlay: 'Play Adhan',
    modePause: 'Pause Only',
    modeOff: 'Off',
    adhanVoiceLabel: 'Adhan Voice (Presets & My MP3s)',
    adhanUrlLabel: 'Adhan MP3 URL',
    adhanVolLabel: 'Adhan Volume',
    fajrVolLabel: 'Fajr Volume',
    fajrAdhanLabel: 'Separate Fajr Adhan',
    fajrUrlLabel: 'Custom Fajr Adhan URL',
    sameAsMainAdhan: 'Same as Main Adhan',
    customUrlOpt: 'Custom MP3 URL...',
    verifiedVoices: 'Verified Adhan Voices',
    myLibraryGroup: 'My MP3 Library',
    resumeAfterAdhan: 'Resume Quran after Adhan',
    resumeAfterAdhanDesc: 'Continues your Surah or MP3 right where it paused',
    saveAdhan: 'Save',
    testAdhan: 'Test Adhan',
    testFajr: 'Test Fajr',
    pauseOnlyDesc: 'Silences speaker audio around prayer time so an external wall clock can play Adhan.',
    prePauseMin: 'Pre-Pause (min)',
    resumeAfterMin: 'Resume After (min)',
    adhanOffDesc: 'Adhan actions are currently turned off. Switch to Play Adhan or Pause Only above.',

    smartSchedulesTitle: 'Smart Schedules',
    addSchedule: 'Add',
    noSchedulesYet: 'No routines yet. Tap + Add to schedule automatic Quran playback.',
    editSchedule: 'Edit Schedule',
    newSchedule: 'New Schedule',
    startTime: 'Start Time',
    endTime: 'End Time',
    daysOfWeek: 'Days of Week',
    stationOrTrack: 'Station or MP3 Track',
    labelOpt: 'Label (optional)',
    enabledLabel: 'Enabled',
    saveSchedule: 'Save Schedule',
    cancel: 'Cancel',

    // Tab 4: Settings
    settingsTitle: 'Settings',
    settingsSub: 'Language, appearance, prayer calibration, telemetry, and updates',
    appearanceTitle: 'Language & Appearance',
    languageLabel: 'Language',
    themeLabel: 'Theme',
    themeDark: 'Dark Emerald',
    themeLight: 'Warm Light',

    locationTitle: 'Location & Prayer Times',
    governorateLabel: 'Tunisian Governorate',
    calcMethodLabel: 'Calculation Method',
    fineCalibration: 'Fine Calibration (±2 min)',
    fineCalibrationDesc: 'Adjust individual prayer times to match your local mosque.',
    syncLocation: 'Sync Location & Calibration',

    audioBoostTitle: 'Audio Boost & Volume Schedule',
    softLimiterLabel: 'Software Audio Boost',
    softLimiterDesc: 'Clean speaker boost without harsh clipping for Quran & Adhan.',
    boostNormal: 'Normal',
    boostLoud: 'Loud +2.5dB',
    boostMax: 'Max +4dB',
    softFajrLabel: 'Soft Fajr Volume',
    softFajrDesc: 'Applied automatically 04:00 – 07:00',
    daytimeVolLabel: 'Daytime Volume',
    daytimeVolDesc: 'Applied automatically 07:00 – 21:00',

    telemetryTitle: 'Clock Telemetry',
    tStatus: 'Status',
    tFirmware: 'Firmware',
    tAuthMode: 'Device Auth',
    tResetReason: 'Last Boot',
    tRssi: 'Wi-Fi Signal',
    tHeap: 'Free Heap',
    tBuffer: 'Audio Buffer',
    tTimeSync: 'Time Sync',
    tLocalTime: 'Clock Time',
    tLocalIp: 'Local IP',
    openLocalUi: 'Open Local LAN UI',

    otaTitle: 'Remote Cloud OTA',
    otaSelectBin: 'Firmware Binary (.bin)',
    otaUploadBtn: 'Upload & Update Clock',
    otaHint: 'Upload compiled firmware.bin over the Internet via your cloud relay — works away from home.',
    otaIdle: 'Idle',

    ytBetaTitle: 'YouTube Relay (Beta)',
    ytBetaSub: 'Optional Render relay to stream YouTube links directly to your clock',
    ytProxyUrlLabel: 'Relay Server URL',
    ytTestProxy: 'Test Relay',
    ytSaveProxy: 'Save URL',
    ytPasteLabel: 'Paste YouTube Link',
    ytPreviewBtn: 'Preview',
    ytPlayOnClock: 'Play on Clock',
    ytRecent: 'Recent YouTube',
    ytClear: 'Clear',
    ytEmptyHist: 'Played YouTube audio links appear here for quick replay.',
    ytNotSetWarn: 'Configure and save your Render Relay URL above to stream YouTube audio.',

    accountTitle: 'Account',
    signOut: 'Sign Out',
    copyUid: 'Copy UID',

    // Modals
    quickPickerTitle: 'Switch Audio Source',
    addStationTitle: 'Add Custom Stream',
    stationNameLabel: 'Station Name',
    stationSubLabel: 'Subtitle',
    stationUrlLabel: 'HTTP/HTTPS MP3 Stream URL',
    addStationBtn: 'Add Station',
    renameTrackTitle: 'Edit MP3 Track',
    saveChanges: 'Save Changes',

    // Confirmations & Toasts
    toastCopiedUid: 'UID copied to clipboard',
    toastSavedLoc: 'Location & calibration synced',
    toastSavedAdhan: 'Adhan settings synced',
    toastSavedSched: 'Schedule synced to clock',
    toastDeletedSched: 'Schedule deleted',
    toastSchedOn: 'Schedule enabled',
    toastSchedOff: 'Schedule paused',
    toastStationAdded: 'Station added',
    toastStationRemoved: 'Station removed',
    toastTrackDeleted: 'Track deleted from library',
    toastPreviewError: 'Could not preview audio in browser',
    toastBoostUpdated: 'Audio boost updated',
    toastVolRulesSynced: 'Volume rules synced',
    toastProxySaved: 'Relay URL saved',
    toastProxyCleared: 'Relay URL cleared',
    toastSeeking: 'Seeking to',
    toastFavAdded: 'Added to Favorites',
    toastFavRemoved: 'Removed from Favorites',
    confirmDeleteSched: 'Delete this schedule?',
    confirmDeleteStation: 'Remove this custom station?',
    confirmClearYt: 'Clear YouTube history?'
  },

  fr: {
    brand: 'Smart Adhan',
    brandFull: 'Smart Adhan & Coran',
    cloudController: 'Maison Connectée Coran & Adhan',

    splashLoading: 'Restauration de la session...',
    authWelcome: 'Bienvenue',
    authSubtitle: 'Pilotez votre enceinte Adhan, plus de 200 récitateurs du Coran, les radios et votre bibliothèque MP3.',
    signInGoogle: 'Continuer avec Google',
    authStaySigned: 'Reste connecté sur cet appareil',
    authPopupBlocked: 'Fenêtre bloquée — redirection vers Google...',
    unauthTitle: 'Station Privée',
    unauthSubtitle: 'Cette station Smart Adhan est réservée au compte Google de son propriétaire.',
    signedInAs: 'Connecté en tant que',
    signOutSwitch: 'Se déconnecter et changer de compte',

    navHome: 'Accueil',
    navAudio: 'Coran & Audio',
    navAdhan: 'Adhan & Horaires',
    navSettings: 'Réglages',

    statusOnline: 'En ligne',
    statusSyncing: 'Synchro',
    statusOffline: 'Hors ligne',
    statusWaiting: 'Connexion',
    viewTelemetry: 'Voir Télémétrie',

    nextPrayer: 'Prochaine prière',
    adhanPlaying: 'Adhan en cours',
    adhanPaused: 'Pause Adhan',
    prayers: { Fajr: 'Fajr', Dhuhr: 'Dhuhr', Asr: 'Asr', Maghrib: 'Maghrib', Isha: 'Isha' },
    daysShort: ['Dim', 'Lun', 'Mar', 'Mer', 'Jeu', 'Ven', 'Sam'],
    everyDay: 'Tous les jours',
    fridayOnly: 'Vendredi',
    noDays: 'Aucun jour',

    nowPlaying: 'En lecture',
    pausedState: 'En pause',
    readyIdle: 'Prêt',
    connecting: 'Connexion...',
    stopping: 'Arrêt...',
    pausing: 'Mise en pause...',
    resuming: 'Reprise...',
    buffering: 'Mise en mémoire...',
    playAll: 'Tout lire',
    skipBack15: '-15s',
    skipFwd15: '+15s',
    clockOfflineState: 'Horloge hors ligne',
    liveBadge: 'EN DIRECT',
    switchSource: 'Changer',
    autoNext: 'Suivant',
    repeatOne: 'Répéter 1',
    autoOff: 'Auto : Off',
    sleepTimer: 'Veille',
    sleepOff: 'Désactivé',
    sleepEndTrack: 'Fin de sourate',
    sleepTitle: 'Minuteur de veille',
    sleepDesc: 'Arrête automatiquement la lecture sur l\'horloge à la fin du délai.',
    sleepActiveToast: 'Minuteur de veille activé',
    sleepStoppedToast: 'Minuteur terminé — lecture arrêtée',
    sleepCancelledToast: 'Minuteur annulé',

    homeShelfTitle: 'Favoris & Ma Bibliothèque',
    uploadMp3: 'Importer MP3',
    seeAll: 'Tout voir',
    emptyShelfTitle: 'Ajoutez un favori ou importez un MP3',
    emptyShelfSub: 'Appuyez ici pour envoyer vos récitations ou adhkar vers votre horloge.',
    uploadedMp3: 'MP3 importé',
    favoriteSurah: 'Sourate favorite',
    favoriteStation: 'Radio favorite',

    audioTitle: 'Coran & Audio',
    audioSub: 'Les 114 Sourates de MP3Quran, radios en direct et vos MP3 cloud',
    segSurahs: '114 Sourates',
    segRadios: 'Radios Direct',
    segLibrary: 'Mes MP3',
    reciterLabel: 'Récitateur',
    changeReciter: 'Changer de récitateur',
    reciterPickerTitle: 'Choisir un récitateur',
    searchReciterPlaceholder: 'Rechercher 200+ récitateurs (Qaloon, Warsh, Sudais...)...',
    pinnedReciters: 'Populaires & Maghreb (Qaloon / Warsh)',
    allReciters: 'Tous les récitateurs complets',
    partialReciters: 'Collections partielles',
    surahsCount: 'Sourates',
    searchSurahPlaceholder: 'Rechercher une sourate (nom ou numéro)...',
    favoritesPinned: 'Favoris épinglés',
    allSurahs: 'Sourates disponibles',
    noMatchingSurah: 'Aucune sourate correspondante',
    surahWord: 'Sourate',
    ayahsUnit: 'versets',
    addCustomStream: 'Ajouter un flux personnalisé',
    mp3QuranRadiosTitle: 'Explorer les radios MP3Quran',
    searchRadioPlaceholder: 'Rechercher une radio Coran...',
    saveToMyStations: 'Ajouter',
    playingTag: 'En cours',
    connectingTag: 'Connexion',
    storageBucket: 'Stockage Cloud (quran)',
    uploadFromDevice: 'Choisir un fichier MP3 (max 50 Mo)',
    categoryLabel: 'Catégorie',
    allCategories: 'Tous',
    trackTitleOpt: 'Titre (optionnel)',
    reciterOpt: 'Récitateur / Description (optionnel)',
    uploadToLibrary: 'Envoyer le MP3',
    savedTracks: 'Pistes enregistrées',
    noTracksYet: 'Importez vos récitations, adhans ou adhkar MP3 pour une lecture en un geste.',
    noTracksInCategory: 'Aucune piste dans cette catégorie.',
    playBtn: 'Lire',
    previewLocal: 'Écouter sur le téléphone',
    stopPreview: 'Arrêter l\'aperçu',
    renameBtn: 'Modifier',
    deleteBtn: 'Supprimer',
    deleteTrackTitle: 'Supprimer cette piste MP3 ?',
    deleteTrackDesc: 'Cette action supprime définitivement le fichier du stockage cloud et de votre bibliothèque.',
    deleteConfirmBtn: 'Supprimer définitivement',

    adhanScheduleTitle: 'Adhan & Programmation',
    adhanScheduleSub: 'Lecture automatique de l\'Adhan et routines Coran quotidiennes',
    adhanPlayerTitle: 'Lecteur Adhan intégré',
    modePlay: 'Jouer l\'Adhan',
    modePause: 'Pause seule',
    modeOff: 'Désactivé',
    adhanVoiceLabel: 'Voix Adhan (Préréglages & Mes MP3)',
    adhanUrlLabel: 'URL MP3 de l\'Adhan',
    adhanVolLabel: 'Volume Adhan',
    fajrVolLabel: 'Volume Fajr',
    fajrAdhanLabel: 'Adhan Fajr distinct',
    fajrUrlLabel: 'URL personnalisée Adhan Fajr',
    sameAsMainAdhan: 'Identique à l\'Adhan principal',
    customUrlOpt: 'URL MP3 personnalisée...',
    verifiedVoices: 'Voix Adhan vérifiées',
    myLibraryGroup: 'Ma bibliothèque MP3',
    resumeAfterAdhan: 'Reprendre le Coran après l\'Adhan',
    resumeAfterAdhanDesc: 'Reprend la sourate ou le MP3 exactement où il s\'est arrêté',
    saveAdhan: 'Enregistrer',
    testAdhan: 'Tester l\'Adhan',
    testFajr: 'Test Fajr',
    pauseOnlyDesc: 'Coupe le son autour de la prière pour laisser une horloge murale diffuser l\'Adhan.',
    prePauseMin: 'Pré-pause (min)',
    resumeAfterMin: 'Reprise après (min)',
    adhanOffDesc: 'Les actions Adhan sont désactivées. Choisissez Jouer l\'Adhan ou Pause seule.',

    smartSchedulesTitle: 'Routines intelligentes',
    addSchedule: 'Ajouter',
    noSchedulesYet: 'Aucune routine. Appuyez sur + Ajouter pour programmer le Coran.',
    editSchedule: 'Modifier la routine',
    newSchedule: 'Nouvelle routine',
    startTime: 'Heure de début',
    endTime: 'Heure de fin',
    daysOfWeek: 'Jours de la semaine',
    stationOrTrack: 'Station ou piste MP3',
    labelOpt: 'Nom (optionnel)',
    enabledLabel: 'Activée',
    saveSchedule: 'Enregistrer',
    cancel: 'Annuler',

    settingsTitle: 'Réglages',
    settingsSub: 'Langue, thème, calibration des prières, télémétrie et mises à jour',
    appearanceTitle: 'Langue & Apparence',
    languageLabel: 'Langue',
    themeLabel: 'Thème',
    themeDark: 'Émeraude Sombre',
    themeLight: 'Crème Clair',

    locationTitle: 'Localisation & Horaires',
    governorateLabel: 'Gouvernorat tunisien',
    calcMethodLabel: 'Méthode de calcul',
    fineCalibration: 'Ajustement fin (±2 min)',
    fineCalibrationDesc: 'Ajustez chaque prière pour correspondre à votre mosquée.',
    syncLocation: 'Synchroniser la ville',

    audioBoostTitle: 'Amplification & Volumes horaires',
    softLimiterLabel: 'Amplification logicielle',
    softLimiterDesc: 'Augmente le volume du haut-parleur sans saturation.',
    boostNormal: 'Normal',
    boostLoud: 'Fort +2.5dB',
    boostMax: 'Max +4dB',
    softFajrLabel: 'Volume doux du Fajr',
    softFajrDesc: 'Appliqué automatiquement de 04:00 à 07:00',
    daytimeVolLabel: 'Volume de journée',
    daytimeVolDesc: 'Appliqué automatiquement de 07:00 à 21:00',

    telemetryTitle: 'Télémétrie de l\'horloge',
    tStatus: 'État',
    tFirmware: 'Firmware',
    tAuthMode: 'Auth appareil',
    tResetReason: 'Dernier démarrage',
    tRssi: 'Signal Wi-Fi',
    tHeap: 'Mémoire libre',
    tBuffer: 'Tampon audio',
    tTimeSync: 'Synchro heure',
    tLocalTime: 'Heure horloge',
    tLocalIp: 'IP locale',
    openLocalUi: 'Interface LAN locale',

    otaTitle: 'Mise à jour Cloud OTA',
    otaSelectBin: 'Fichier Firmware (.bin)',
    otaUploadBtn: 'Envoyer et mettre à jour',
    otaHint: 'Envoyez firmware.bin à distance via votre relais cloud, même hors de chez vous.',
    otaIdle: 'Prêt',

    ytBetaTitle: 'Relais YouTube (Bêta)',
    ytBetaSub: 'Relais Render optionnel pour diffuser un lien YouTube sur l\'horloge',
    ytProxyUrlLabel: 'URL du serveur relais',
    ytTestProxy: 'Tester le relais',
    ytSaveProxy: 'Enregistrer URL',
    ytPasteLabel: 'Coller un lien YouTube',
    ytPreviewBtn: 'Aperçu',
    ytPlayOnClock: 'Diffuser sur l\'horloge',
    ytRecent: 'Historique YouTube',
    ytClear: 'Effacer',
    ytEmptyHist: 'Vos liens YouTube récents apparaîtront ici.',
    ytNotSetWarn: 'Configurez et enregistrez votre URL de relais Render ci-dessus.',

    accountTitle: 'Compte',
    signOut: 'Déconnexion',
    copyUid: 'Copier UID',

    quickPickerTitle: 'Choisir une source audio',
    addStationTitle: 'Ajouter un flux personnalisé',
    stationNameLabel: 'Nom de la station',
    stationSubLabel: 'Sous-titre',
    stationUrlLabel: 'URL du flux MP3 HTTP/HTTPS',
    addStationBtn: 'Ajouter la station',
    renameTrackTitle: 'Modifier la piste MP3',
    saveChanges: 'Enregistrer',

    toastCopiedUid: 'UID copié',
    toastSavedLoc: 'Ville et ajustements synchronisés',
    toastSavedAdhan: 'Réglages Adhan synchronisés',
    toastSavedSched: 'Routine synchronisée',
    toastDeletedSched: 'Routine supprimée',
    toastSchedOn: 'Routine activée',
    toastSchedOff: 'Routine en pause',
    toastStationAdded: 'Station ajoutée',
    toastStationRemoved: 'Station supprimée',
    toastTrackDeleted: 'Piste supprimée de la bibliothèque',
    toastPreviewError: 'Impossible de pré-écouter ce fichier',
    toastBoostUpdated: 'Amplification mise à jour',
    toastVolRulesSynced: 'Règles de volume synchronisées',
    toastProxySaved: 'URL du relais enregistrée',
    toastProxyCleared: 'URL du relais effacée',
    toastSeeking: 'Avance vers',
    toastFavAdded: 'Ajouté aux favoris',
    toastFavRemoved: 'Retiré des favoris',
    confirmDeleteSched: 'Supprimer cette routine ?',
    confirmDeleteStation: 'Supprimer cette station personnalisée ?',
    confirmClearYt: 'Effacer l\'historique YouTube ?'
  },

  ar: {
    brand: 'الأذان الذكي',
    brandFull: 'الأذان الذكي والقرآن',
    cloudController: 'جهاز الأذان والقرآن المنزلي',

    splashLoading: 'جاري استعادة الجلسة...',
    authWelcome: 'مرحباً بك',
    authSubtitle: 'تحكّم في جهاز الأذان، أكثر من ٢٠٠ قارئ للقرآن الكريم، الإذاعات المباشرة ومكتبتك الصوتية من أي مكان.',
    signInGoogle: 'المتابعة عبر Google',
    authStaySigned: 'يبقى الحساب مسجّلاً على هذا الجهاز',
    authPopupBlocked: 'تم حظر النافذة — جاري التحويل لتسجيل الدخول...',
    unauthTitle: 'جهاز خاص',
    unauthSubtitle: 'هذا الجهاز مقفل ومخصّص لحساب المالك فقط.',
    signedInAs: 'الحساب المسجّل',
    signOutSwitch: 'تسجيل الخروج وتبديل الحساب',

    navHome: 'الرئيسية',
    navAudio: 'القرآن والصوت',
    navAdhan: 'الأذان والجدول',
    navSettings: 'الإعدادات',

    statusOnline: 'متصل',
    statusSyncing: 'مزامنة',
    statusOffline: 'غير متصل',
    statusWaiting: 'جاري الاتصال',
    viewTelemetry: 'عرض بيانات الجهاز',

    nextPrayer: 'الصلاة القادمة',
    adhanPlaying: 'الأذان يصدح الآن',
    adhanPaused: 'توقف للأذان',
    prayers: { Fajr: 'الفجر', Dhuhr: 'الظهر', Asr: 'العصر', Maghrib: 'المغرب', Isha: 'العشاء' },
    daysShort: ['أحد', 'إثنين', 'ثلاثاء', 'أربعاء', 'خميس', 'جمعة', 'سبت'],
    everyDay: 'كل يوم',
    fridayOnly: 'الجمعة',
    noDays: 'بدون أيام',

    nowPlaying: 'قيد التشغيل',
    pausedState: 'متوقف مؤقتاً',
    readyIdle: 'جاهز',
    connecting: 'جاري الاتصال...',
    stopping: 'جاري الإيقاف...',
    pausing: 'إيقاف مؤقت...',
    resuming: 'جاري الاستئناف...',
    buffering: 'جاري التحميل...',
    playAll: 'تشغيل الكل',
    skipBack15: '-15ث',
    skipFwd15: '+15ث',
    clockOfflineState: 'الجهاز غير متصل',
    liveBadge: 'مباشر',
    switchSource: 'تبديل',
    autoNext: 'تلقائي',
    repeatOne: 'تكرار',
    autoOff: 'التلقائي: إيقاف',
    sleepTimer: 'مؤقت النوم',
    sleepOff: 'إيقاف',
    sleepEndTrack: 'نهاية السورة',
    sleepTitle: 'مؤقت النوم',
    sleepDesc: 'يُوقف التشغيل على الجهاز تلقائياً عند انتهاء الوقت المحدّد.',
    sleepActiveToast: 'تم تفعيل مؤقت النوم',
    sleepStoppedToast: 'انتهى مؤقت النوم — تم إيقاف التشغيل',
    sleepCancelledToast: 'تم إلغاء مؤقت النوم',

    homeShelfTitle: 'المفضلة ومكتبتي الصوتية',
    uploadMp3: 'رفع MP3',
    seeAll: 'عرض الكل',
    emptyShelfTitle: 'أضف سورة للمفضلة أو ارفع ملف MP3',
    emptyShelfSub: 'اضغط هنا لرفع التلاوات أو الأذكار مباشرة إلى جهازك.',
    uploadedMp3: 'ملف MP3 مرفوع',
    favoriteSurah: 'سورة مفضلة',
    favoriteStation: 'إذاعة مفضلة',

    audioTitle: 'القرآن والصوتيات',
    audioSub: '١١٤ سورة من أكثر من ٢٠٠ قارئ، إذاعات القرآن، وملفات MP3 السحابية',
    segSurahs: '١١٤ سورة',
    segRadios: 'إذاعات مباشرة',
    segLibrary: 'ملفاتي MP3',
    reciterLabel: 'القارئ',
    changeReciter: 'تغيير القارئ',
    reciterPickerTitle: 'اختر القارئ',
    searchReciterPlaceholder: 'ابحث في +٢٠٠ قارئ (قالون، ورش، السديس، الحصري...)...',
    pinnedReciters: 'الأكثر شهرة ورواية قالون وورش',
    allReciters: 'جميع المصاحف الكاملة (١١٤ سورة)',
    partialReciters: 'تلاوات جزئية',
    surahsCount: 'سورة',
    searchSurahPlaceholder: 'ابحث باسم السورة أو رقمها...',
    favoritesPinned: 'المفضلة المثبّتة',
    allSurahs: 'السور المتوفرة',
    noMatchingSurah: 'لا توجد سورة مطابقة',
    surahWord: 'سورة',
    ayahsUnit: 'آية',
    addCustomStream: 'إضافة رابط بث مخصص',
    mp3QuranRadiosTitle: 'تصفح إذاعات MP3Quran المباشرة',
    searchRadioPlaceholder: 'ابحث عن إذاعة قرآنية...',
    saveToMyStations: 'حفظ',
    playingTag: 'يعمل الآن',
    connectingTag: 'اتصال',
    storageBucket: 'التخزين السحابي (quran)',
    uploadFromDevice: 'اختر ملف MP3 (الحد الأقصى 50 MB)',
    categoryLabel: 'التصنيف',
    allCategories: 'الكل',
    trackTitleOpt: 'العنوان (اختياري)',
    reciterOpt: 'القارئ / الوصف (اختياري)',
    uploadToLibrary: 'رفع الملف إلى المكتبة',
    savedTracks: 'الملفات المحفوظة',
    noTracksYet: 'ارفع تلاواتك أو أصوات الأذان أو الأذكار بصيغة MP3 لتشغيلها وجدولتها بلمسة واحدة.',
    noTracksInCategory: 'لا توجد ملفات في هذا التصنيف بعد.',
    playBtn: 'تشغيل',
    previewLocal: 'استماع على الهاتف',
    stopPreview: 'إيقاف المعاينة',
    renameBtn: 'تعديل',
    deleteBtn: 'حذف',
    deleteTrackTitle: 'حذف ملف MP3؟',
    deleteTrackDesc: 'سيتم حذف الملف نهائياً من التخزين السحابي ومكتبتك الصوتية.',
    deleteConfirmBtn: 'حذف نهائي',

    adhanScheduleTitle: 'الأذان والجدولة',
    adhanScheduleSub: 'تشغيل الأذان تلقائياً وجدولة تلاوات القرآن اليومية',
    adhanPlayerTitle: 'مشغّل الأذان المدمج',
    modePlay: 'تشغيل الأذان',
    modePause: 'إيقاف مؤقت',
    modeOff: 'معطّل',
    adhanVoiceLabel: 'صوت الأذان (أصوات جاهزة أو مكتبتي)',
    adhanUrlLabel: 'رابط ملف الأذان MP3',
    adhanVolLabel: 'صوت الأذان',
    fajrVolLabel: 'صوت الفجر',
    fajrAdhanLabel: 'أذان خاص للفجر',
    fajrUrlLabel: 'رابط مخصص لأذان الفجر',
    sameAsMainAdhan: 'نفس الأذان الرئيسي',
    customUrlOpt: 'رابط MP3 مخصص...',
    verifiedVoices: 'أصوات أذان معتمدة',
    myLibraryGroup: 'مكتبتي الصوتية MP3',
    resumeAfterAdhan: 'استئناف القرآن بعد الأذان',
    resumeAfterAdhanDesc: 'يكمل السورة أو الملف من نفس الدقيقة بعد انتهاء الأذان',
    saveAdhan: 'حفظ',
    testAdhan: 'تجربة الأذان',
    testFajr: 'تجربة الفجر',
    pauseOnlyDesc: 'يكتم الصوت مؤقتاً عند وقت الصلاة لترك ساعة الأذان الخارجية تؤذن.',
    prePauseMin: 'قبل الأذان (دقيقة)',
    resumeAfterMin: 'الاستئناف بعد (دقيقة)',
    adhanOffDesc: 'إجراءات الأذان معطّلة حالياً. اختر تشغيل الأذان أو الإيقاف المؤقت أعلاه.',

    smartSchedulesTitle: 'الجداول الذكية',
    addSchedule: 'إضافة',
    noSchedulesYet: 'لا توجد جداول بعد. اضغط إضافة لجدولة تشغيل القرآن تلقائياً.',
    editSchedule: 'تعديل الجدول',
    newSchedule: 'جدول جديد',
    startTime: 'وقت البداية',
    endTime: 'وقت النهاية',
    daysOfWeek: 'أيام الأسبوع',
    stationOrTrack: 'الإذاعة أو ملف MP3',
    labelOpt: 'التسمية (اختياري)',
    enabledLabel: 'مفعّل',
    saveSchedule: 'حفظ الجدول',
    cancel: 'إلغاء',

    settingsTitle: 'الإعدادات',
    settingsSub: 'اللغة، المظهر، ضبط المواقيت، بيانات الجهاز والتحديثات',
    appearanceTitle: 'اللغة والمظهر',
    languageLabel: 'اللغة',
    themeLabel: 'المظهر',
    themeDark: 'زمردي داكن',
    themeLight: 'كريمي فاتح',

    locationTitle: 'الموقع ومواقيت الصلاة',
    governorateLabel: 'الولاية (تونس)',
    calcMethodLabel: 'طريقة الحساب',
    fineCalibration: 'ضبط دقيق (±٢ دقيقة)',
    fineCalibrationDesc: 'عدّل توقيت كل صلاة لمطابقة مسجدك المحلي.',
    syncLocation: 'مزامنة الموقع والضبط',

    audioBoostTitle: 'تضخيم الصوت وقواعد الوقت',
    softLimiterLabel: 'تضخيم الصوت البرمجي',
    softLimiterDesc: 'يرفع صوت السماعة بنقاء دون تشويش للقرآن والأذان.',
    boostNormal: 'عادي',
    boostLoud: 'عالي +2.5dB',
    boostMax: 'أقصى +4dB',
    softFajrLabel: 'صوت الفجر الهادئ',
    softFajrDesc: 'يُطبّق تلقائياً من 04:00 إلى 07:00',
    daytimeVolLabel: 'صوت النهار',
    daytimeVolDesc: 'يُطبّق تلقائياً من 07:00 إلى 21:00',

    telemetryTitle: 'بيانات الجهاز (التشخيص)',
    tStatus: 'الحالة',
    tFirmware: 'إصدار النظام',
    tAuthMode: 'مصادقة الجهاز',
    tResetReason: 'آخر تشغيل',
    tRssi: 'إشارة الواي فاي',
    tHeap: 'الذاكرة الحرة',
    tBuffer: 'ذاكرة البث',
    tTimeSync: 'مزامنة الوقت',
    tLocalTime: 'توقيت الجهاز',
    tLocalIp: 'عنوان IP المحلي',
    openLocalUi: 'فتح الواجهة المحلية',

    otaTitle: 'التحديث السحابي عن بُعد (OTA)',
    otaSelectBin: 'ملف التحديث (.bin)',
    otaUploadBtn: 'رفع وتحديث الجهاز',
    otaHint: 'ارفع ملف firmware.bin عبر الإنترنت لتحديث الجهاز حتى خارج المنزل.',
    otaIdle: 'جاهز',

    ytBetaTitle: 'بث يوتيوب (تجريبي)',
    ytBetaSub: 'خادم وسيط اختياري لبث روابط يوتيوب مباشرة إلى الجهاز',
    ytProxyUrlLabel: 'رابط الخادم الوسيط (Render)',
    ytTestProxy: 'اختبار الخادم',
    ytSaveProxy: 'حفظ الرابط',
    ytPasteLabel: 'ألصق رابط يوتيوب',
    ytPreviewBtn: 'معاينة',
    ytPlayOnClock: 'تشغيل على الجهاز',
    ytRecent: 'السجل الأخير',
    ytClear: 'مسح',
    ytEmptyHist: 'ستظهر روابط يوتيوب الأخيرة هنا لإعادة تشغيلها بلمسة واحدة.',
    ytNotSetWarn: 'أضف واحفظ رابط خادم Render أعلاه لتشغيل روابط يوتيوب.',

    accountTitle: 'الحساب',
    signOut: 'تسجيل الخروج',
    copyUid: 'نسخ UID',

    quickPickerTitle: 'اختيار مصدر الصوت',
    addStationTitle: 'إضافة بث مخصص',
    stationNameLabel: 'اسم الإذاعة',
    stationSubLabel: 'الوصف',
    stationUrlLabel: 'رابط البث MP3 (HTTP/HTTPS)',
    addStationBtn: 'إضافة الإذاعة',
    renameTrackTitle: 'تعديل ملف MP3',
    saveChanges: 'حفظ التعديلات',

    toastCopiedUid: 'تم نسخ المعرّف UID',
    toastSavedLoc: 'تمت مزامنة الموقع والضبط',
    toastSavedAdhan: 'تم حفظ إعدادات الأذان',
    toastSavedSched: 'تمت مزامنة الجدول',
    toastDeletedSched: 'تم حذف الجدول',
    toastSchedOn: 'تم تفعيل الجدول',
    toastSchedOff: 'تم إيقاف الجدول مؤقتاً',
    toastStationAdded: 'تمت إضافة الإذاعة',
    toastStationRemoved: 'تم حذف الإذاعة',
    toastTrackDeleted: 'تم حذف الملف من المكتبة',
    toastPreviewError: 'تعذّر تشغيل المعاينة على المتصفح',
    toastBoostUpdated: 'تم تحديث تضخيم الصوت',
    toastVolRulesSynced: 'تمت مزامنة قواعد الصوت',
    toastProxySaved: 'تم حفظ رابط الخادم الوسيط',
    toastProxyCleared: 'تم مسح رابط الخادم الوسيط',
    toastSeeking: 'الانتقال إلى',
    toastFavAdded: 'أُضيف إلى المفضلة',
    toastFavRemoved: 'أُزيل من المفضلة',
    confirmDeleteSched: 'هل تريد حذف هذا الجدول؟',
    confirmDeleteStation: 'هل تريد حذف هذه الإذاعة المخصصة؟',
    confirmClearYt: 'هل تريد مسح سجل يوتيوب؟'
  }
};

let currentLang = loadInitialLang();

function loadInitialLang() {
  try {
    const saved = localStorage.getItem(STORAGE_KEY);
    if (saved && DICT[saved]) return saved;
  } catch (_) {}
  const nav = (navigator.language || 'en').slice(0, 2).toLowerCase();
  return DICT[nav] ? nav : 'en';
}

export function getLang() {
  return currentLang;
}

export function isRTL() {
  return currentLang === 'ar';
}

export function setLang(lang) {
  if (!DICT[lang]) return;
  currentLang = lang;
  try { localStorage.setItem(STORAGE_KEY, lang); } catch (_) {}
  applyDocumentDirection();
}

export function applyDocumentDirection() {
  document.documentElement.lang = currentLang;
  document.documentElement.dir = isRTL() ? 'rtl' : 'ltr';
}

export function t(key) {
  return (DICT[currentLang] && DICT[currentLang][key] !== undefined)
    ? DICT[currentLang][key]
    : (DICT.en[key] ?? key);
}

export function tPrayer(key) {
  const map = DICT[currentLang]?.prayers || DICT.en.prayers;
  return map[key] || key;
}

export function tDay(index) {
  const arr = DICT[currentLang]?.daysShort || DICT.en.daysShort;
  return arr[index] || '';
}

export function tDaysMask(mask) {
  if ((mask & 0x7F) === 0x7F) return t('everyDay');
  if (mask === (1 << 5)) return t('fridayOnly');
  const out = [];
  for (let i = 0; i < 7; i++) {
    if (mask & (1 << i)) out.push(tDay(i));
  }
  return out.length ? out.join(', ') : t('noDays');
}

export function tCity(cityId) {
  const g = GOVERNORATES.find(
    (x) => x.id.toLowerCase() === String(cityId || '').toLowerCase()
  );
  if (!g) return cityId || 'Tunis';
  return g[currentLang] || g.en;
}

export function tReciter(rec) {
  if (!rec) return '';
  return currentLang === 'ar' ? (rec.ar || rec.name) : (rec.name || rec.ar);
}

export function tRewaya(rec) {
  if (!rec) return '';
  return currentLang === 'ar' ? (rec.rewayaAr || rec.rewaya || '') : (rec.rewaya || '');
}

export function tSurahName(surahObj) {
  if (!surahObj) return '';
  if (currentLang === 'ar') return surahObj.ar;
  if (currentLang === 'fr') return surahObj.fr;
  return surahObj.en;
}

export function tSurahByNum(num) {
  const s = SURAHS[num - 1];
  return s ? tSurahName(s) : String(num);
}

export function tAdhanPreset(preset) {
  if (!preset) return '';
  return preset[currentLang] || preset.en;
}

export function tCalcMethod(method) {
  if (!method) return '';
  return method[currentLang] || method.en;
}

export function tCategory(catId) {
  const cat = LIBRARY_CATEGORIES.find((c) => c.id === catId);
  if (!cat) return catId || '';
  return cat[currentLang] || cat.en;
}

export function applyStaticI18n(root = document) {
  root.querySelectorAll('[data-i18n]').forEach((el) => {
    const key = el.dataset.i18n;
    if (key) el.textContent = t(key);
  });
  root.querySelectorAll('[data-i18n-placeholder]').forEach((el) => {
    const key = el.dataset.i18nPlaceholder;
    if (key) el.placeholder = t(key);
  });
  root.querySelectorAll('[data-i18n-title]').forEach((el) => {
    const key = el.dataset.i18nTitle;
    if (key) el.title = t(key);
  });
}

export { GOVERNORATES, RECITERS, SURAHS, ADHAN_PRESETS, CALC_METHODS, LIBRARY_CATEGORIES };
