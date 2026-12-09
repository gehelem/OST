// js/i18n.js — tiny local dictionary for UI3-only strings: labels this
// client invents itself (panel titles, checkbox labels, tooltips, status
// words, empty-state text...) that the backend never sends at all, because
// they don't exist server-side — as opposed to property/element labels,
// which DO come translated from the server already (see
// documentation/content/dev/dev-client/*.md) and must never be duplicated
// here.
//
// Gilles, 2026-09-30, having noticed "True horizon" (the sky dome's own
// settings panel) stayed in English regardless of the selected language:
// "tu mets en place pas mal de libellés spécifiques (qui sont locaux à
// l'appli et pas gérés par le backend) ... ajoute donc une mécanique avec
// un dictionnaire de traduction local dédié, qui pointe sur le même
// language que celui selectionné pour le backend".
//
// Deliberately NOT a general-purpose i18n framework — no pluralization, no
// ICU message syntax, no ${} interpolation beyond simple concatenation at
// the call site. Just enough to keep local-only strings from being
// silently English-only while everything server-sourced already follows
// the selected language.
//
// Language tracking: this module has no connection of its own to read
// from - it mirrors core/connection.js's own `language` field (the single
// source of truth already used for DU/IL/LO), kept in sync by app.js's two
// call sites that ever change it (the initial connect() and the flag
// buttons' own click handler). See setLanguage()/getLanguage().

const DEFAULT_LANG = "en";
let currentLang = DEFAULT_LANG;

export function setLanguage(lang) {
  currentLang = lang || DEFAULT_LANG;
}

export function getLanguage() {
  return currentLang;
}

/** Every UI3-local string lives here, one entry per supported language
 * (same 5 as the flag buttons: en/fr/de/it/es). Keys are short dotted ids
 * grouped by where they're used, not the English text itself, so a key
 * never silently goes stale if the English wording changes later. */
const STRINGS = {
  // ---- shared across several templates/panels ----------------------------
  "common.other": { en: "Other", fr: "Autre", de: "Sonstiges", it: "Altro", es: "Otro" },
  "common.actions": { en: "Actions", fr: "Actions", de: "Aktionen", it: "Azioni", es: "Acciones" },
  "common.moduleInfo": { en: "Info", fr: "Infos", de: "Info", it: "Info", es: "Información" },
  "common.disableTemplates": { en: "Disable templates", fr: "Désactiver les templates", de: "Vorlagen deaktivieren", it: "Disattiva i template", es: "Desactivar las plantillas" },
  "common.disableTemplatesHint": { en: "Force the generic property view for this module (dev mode)", fr: "Force la vue générique des propriétés pour ce module (mode développement)", de: "Erzwingt die generische Eigenschaftsansicht für dieses Modul (Entwicklermodus)", it: "Forza la vista generica delle proprietà per questo modulo (modalità sviluppo)", es: "Fuerza la vista genérica de propiedades para este módulo (modo desarrollo)" },
  "common.moduleNotFound": { en: "Module not found (unloaded?)", fr: "Module introuvable (déchargé ?)", de: "Modul nicht gefunden (entladen?)", it: "Modulo non trovato (scaricato?)", es: "Módulo no encontrado (¿descargado?)" },
  "common.general": { en: "General", fr: "Général", de: "Allgemein", it: "Generale", es: "General" },
  "common.close": { en: "Close", fr: "Fermer", de: "Schließen", it: "Chiudi", es: "Cerrar" },
  "common.cancel": { en: "Cancel", fr: "Annuler", de: "Abbrechen", it: "Annulla", es: "Cancelar" },
  "common.save": { en: "Save", fr: "Enregistrer", de: "Speichern", it: "Salva", es: "Guardar" },
  "common.editProperty": { en: "Edit", fr: "Modifier", de: "Bearbeiten", it: "Modifica", es: "Editar" },
  "common.editRow": { en: "Edit row", fr: "Modifier la ligne", de: "Zeile bearbeiten", it: "Modifica riga", es: "Editar fila" },
  "common.moveUp": { en: "Move up", fr: "Monter", de: "Nach oben", it: "Sposta su", es: "Subir" },
  "common.moveDown": { en: "Move down", fr: "Descendre", de: "Nach unten", it: "Sposta giù", es: "Bajar" },
  "common.deleteRow": { en: "Delete row", fr: "Supprimer la ligne", de: "Zeile löschen", it: "Elimina riga", es: "Eliminar fila" },
  "common.deleteRowConfirm": { en: "Delete this row?", fr: "Supprimer cette ligne ?", de: "Diese Zeile löschen?", it: "Eliminare questa riga?", es: "¿Eliminar esta fila?" },
  "common.noImage": { en: "No image", fr: "Aucune image", de: "Kein Bild", it: "Nessuna immagine", es: "Sin imagen" },
  "common.noVideo": { en: "No video", fr: "Aucune vidéo", de: "Kein Video", it: "Nessun video", es: "Sin vídeo" },
  "common.profile": { en: "Profile", fr: "Profil", de: "Profil", it: "Profilo", es: "Perfil" },
  "common.profileNamePlaceholder": { en: "profile name", fr: "nom du profil", de: "Profilname", it: "nome profilo", es: "nombre del perfil" },
  "common.loadProfile": { en: "Load", fr: "Charger", de: "Laden", it: "Carica", es: "Cargar" },
  "common.loadAProfile": { en: "Load a profile", fr: "Charger un profil", de: "Ein Profil laden", it: "Carica un profilo", es: "Cargar un perfil" },
  "common.saveAsProfile": { en: "Save as…", fr: "Enregistrer sous…", de: "Speichern als…", it: "Salva come…", es: "Guardar como…" },
  "common.saveAsNewProfile": { en: "Save as a new profile", fr: "Enregistrer sous un nouveau nom", de: "Als neues Profil speichern", it: "Salva come nuovo profilo", es: "Guardar como nuevo perfil" },
  "common.chooseProfile": { en: "(choose)", fr: "(choisir)", de: "(auswählen)", it: "(scegli)", es: "(elegir)" },
  "common.noProfilesYet": { en: "(none yet)", fr: "(aucun pour l'instant)", de: "(noch keine)", it: "(nessuno ancora)", es: "(ninguno aún)" },
  "common.notAvailable": { en: "Not available", fr: "Non disponible", de: "Nicht verfügbar", it: "Non disponibile", es: "No disponible" },

  // ---- INDI-style property/element status words (dom.js) -----------------
  "status.standby": { en: "Standby", fr: "En attente", de: "Bereit", it: "Standby", es: "En espera" },
  "status.ok": { en: "OK", fr: "OK", de: "OK", it: "OK", es: "OK" },
  "status.busy": { en: "Busy", fr: "Occupé", de: "Beschäftigt", it: "Occupato", es: "Ocupado" },
  "status.error": { en: "Error", fr: "Erreur", de: "Fehler", it: "Errore", es: "Error" },
  "status.connecting": { en: "Connecting", fr: "Connexion en cours", de: "Verbinde", it: "Connessione in corso", es: "Conectando" },
  "status.connected": { en: "Connected", fr: "Connecté", de: "Verbunden", it: "Connesso", es: "Conectado" },
  "status.disconnected": { en: "Disconnected", fr: "Déconnecté", de: "Getrennt", it: "Disconnesso", es: "Desconectado" },
  "status.actionNotSent": { en: "Not connected - action not sent", fr: "Non connecté - action non envoyée", de: "Nicht verbunden - Aktion nicht gesendet", it: "Non connesso - azione non inviata", es: "No conectado - acción no enviada" },

  // ---- app chrome: connect bar, top-right icon buttons (app.js/index.html) -
  "chrome.parameters": { en: "Parameters", fr: "Paramètres", de: "Parameter", it: "Parametri", es: "Parámetros" },
  "chrome.hideAllPanels": { en: "Hide all panels", fr: "Masquer toutes les fenêtres", de: "Alle Fenster ausblenden", it: "Nascondi tutte le finestre", es: "Ocultar todas las ventanas" },
  "chrome.showAllPanels": { en: "Show all panels", fr: "Afficher toutes les fenêtres", de: "Alle Fenster einblenden", it: "Mostra tutte le finestre", es: "Mostrar todas las ventanas" },
  "chrome.reorganizePanels": { en: "Reorganize panels", fr: "Réorganiser les fenêtres", de: "Fenster neu anordnen", it: "Riorganizza le finestre", es: "Reorganizar las ventanas" },
  "chrome.moreMenu": { en: "More", fr: "Plus", de: "Mehr", it: "Altro", es: "Más" },
  "chrome.uiSize": { en: "UI size", fr: "Taille de l'interface", de: "Oberflächengröße", it: "Dimensione interfaccia", es: "Tamaño de la interfaz" },
  "chrome.toggleTheme": { en: "Toggle theme", fr: "Changer de thème", de: "Design umschalten", it: "Cambia tema", es: "Cambiar tema" },
  "chrome.login": { en: "Login", fr: "Connexion", de: "Anmelden", it: "Accedi", es: "Iniciar sesión" },
  "chrome.logs": { en: "Logs", fr: "Journaux", de: "Protokolle", it: "Log", es: "Registros" },
  "chrome.connect": { en: "Connect", fr: "Connecter", de: "Verbinden", it: "Connetti", es: "Conectar" },
  "chrome.resize": { en: "Resize", fr: "Redimensionner", de: "Größe ändern", it: "Ridimensiona", es: "Redimensionar" },
  "chrome.hide": { en: "Hide", fr: "Masquer", de: "Ausblenden", it: "Nascondi", es: "Ocultar" },
  "chrome.parametersPrefix": { en: "Parameters — ", fr: "Paramètres — ", de: "Parameter — ", it: "Parametri — ", es: "Parámetros — " },
  "chrome.activeBackends": { en: "Active servers", fr: "Serveurs actifs", de: "Aktive Server", it: "Server attivi", es: "Servidores activos" },
  "chrome.noActiveBackends": { en: "No server connected yet.", fr: "Aucun serveur connecté pour l'instant.", de: "Noch kein Server verbunden.", it: "Nessun server ancora connesso.", es: "Aún no hay servidores conectados." },
  "chrome.backendColor": { en: "Server color", fr: "Couleur du serveur", de: "Server-Farbe", it: "Colore del server", es: "Color del servidor" },
  "chrome.recentServers": { en: "Recent servers", fr: "Serveurs récents", de: "Letzte Server", it: "Server recenti", es: "Servidores recientes" },
  "chrome.noHistoryYet": { en: "No history yet.", fr: "Aucun historique pour l'instant.", de: "Noch kein Verlauf.", it: "Ancora nessuna cronologia.", es: "Aún no hay historial." },
  "chrome.removeServer": { en: "Remove", fr: "Supprimer", de: "Entfernen", it: "Rimuovi", es: "Eliminar" },
  "chrome.clearCache": { en: "Clear cache + localStorage", fr: "Vider le cache + localStorage", de: "Cache + localStorage leeren", it: "Svuota cache + localStorage", es: "Vaciar caché + localStorage" },
  "chrome.clearCacheConfirm": { en: "Clear all locally stored settings/layout and reload? You'll need to reconnect.", fr: "Vider tous les réglages/dispositions stockés localement et recharger ? Il faudra se reconnecter.", de: "Alle lokal gespeicherten Einstellungen/Layouts löschen und neu laden? Eine erneute Verbindung ist danach nötig.", it: "Svuotare tutte le impostazioni/layout salvati localmente e ricaricare? Dovrai riconnetterti.", es: "¿Vaciar todos los ajustes/diseños guardados localmente y recargar? Tendrás que reconectar." },
  "credits.title": { en: "Credits", fr: "Crédits", de: "Danksagungen", it: "Crediti", es: "Créditos" },
  "credits.intro": { en: "This app builds on several free/open-source projects:", fr: "Cette application s'appuie sur plusieurs projets libres/open-source :", de: "Diese App baut auf mehreren freien/Open-Source-Projekten auf:", it: "Questa app si basa su diversi progetti liberi/open-source:", es: "Esta aplicación se basa en varios proyectos libres/de código abierto:" },
  "credits.backendLabel": { en: "Backend:", fr: "Backend :", de: "Backend:", it: "Backend:", es: "Backend:" },
  "credits.frontLabel": { en: "Front:", fr: "Front :", de: "Front:", it: "Front:", es: "Front:" },
  "credits.aladin.name": { en: "Aladin Lite (CDS, Strasbourg)", fr: "Aladin Lite (CDS, Strasbourg)", de: "Aladin Lite (CDS, Straßburg)", it: "Aladin Lite (CDS, Strasburgo)", es: "Aladin Lite (CDS, Estrasburgo)" },
  "credits.aladin.desc": { en: "HiPS sky-survey background in the planetarium view", fr: "Fond de ciel HiPS dans la vue planétarium", de: "HiPS-Himmelshintergrund in der Planetariumsansicht", it: "Sfondo cielo HiPS nella vista planetario", es: "Fondo de cielo HiPS en la vista del planetario" },
  "credits.d3celestial.name": { en: "D3 Celestial", fr: "D3 Celestial", de: "D3 Celestial", it: "D3 Celestial", es: "D3 Celestial" },
  "credits.d3celestial.desc": { en: "Milky Way outline, constellation lines and Messier catalog data", fr: "Contour de la Voie lactée, lignes de constellations et catalogue Messier", de: "Milchstraßenumriss, Sternbildlinien und Messier-Katalogdaten", it: "Contorno della Via Lattea, linee delle costellazioni e dati del catalogo Messier", es: "Contorno de la Vía Láctea, líneas de constelaciones y datos del catálogo Messier" },
  "credits.hyg.name": { en: "HYG Database", fr: "HYG Database", de: "HYG Database", it: "HYG Database", es: "HYG Database" },
  "credits.hyg.desc": { en: "Star catalog and proper names", fr: "Catalogue d'étoiles et noms propres", de: "Sternkatalog und Eigennamen", it: "Catalogo stellare e nomi propri", es: "Catálogo de estrellas y nombres propios" },
  "credits.openngc.name": { en: "OpenNGC", fr: "OpenNGC", de: "OpenNGC", it: "OpenNGC", es: "OpenNGC" },
  "credits.openngc.desc": { en: "Messier object orientation data", fr: "Données d'orientation des objets Messier", de: "Orientierungsdaten der Messier-Objekte", it: "Dati di orientamento degli oggetti Messier", es: "Datos de orientación de los objetos Messier" },
  "credits.chartjs.name": { en: "Chart.js", fr: "Chart.js", de: "Chart.js", it: "Chart.js", es: "Chart.js" },
  "credits.chartjs.desc": { en: "Charts (focus curve, guiding graphs...)", fr: "Graphiques (courbe de focus, graphes de guidage...)", de: "Diagramme (Fokuskurve, Guiding-Graphen...)", it: "Grafici (curva del focus, grafici di guida...)", es: "Gráficos (curva de enfoque, gráficos de guiado...)" },
  "credits.chartjsErrorBars.name": { en: "chartjs-chart-error-bars", fr: "chartjs-chart-error-bars", de: "chartjs-chart-error-bars", it: "chartjs-chart-error-bars", es: "chartjs-chart-error-bars" },
  "credits.chartjsErrorBars.desc": { en: "Error bars on the focus curve chart", fr: "Barres d'erreur sur le graphique de courbe de focus", de: "Fehlerbalken im Fokuskurven-Diagramm", it: "Barre di errore nel grafico della curva del focus", es: "Barras de error en el gráfico de la curva de enfoque" },
  "credits.astronomyEngine.name": { en: "Astronomy Engine", fr: "Astronomy Engine", de: "Astronomy Engine", it: "Astronomy Engine", es: "Astronomy Engine" },
  "credits.astronomyEngine.desc": { en: "Every position/time calculation in the planetarium", fr: "Tous les calculs de position/temps du planétarium", de: "Alle Positions-/Zeitberechnungen im Planetarium", it: "Tutti i calcoli di posizione/tempo nel planetario", es: "Todos los cálculos de posición/tiempo del planetario" },
  "credits.d3geo.name": { en: "d3-geo", fr: "d3-geo", de: "d3-geo", it: "d3-geo", es: "d3-geo" },
  "credits.d3geo.desc": { en: "Adapted for clipping the sky dome's edge", fr: "Adapté pour le découpage du bord du dôme céleste", de: "Angepasst für das Beschneiden des Himmelskuppelrands", it: "Adattato per il ritaglio del bordo della cupola celeste", es: "Adaptado para recortar el borde de la cúpula celeste" },
  "credits.materialSymbols.name": { en: "Material Symbols (Google)", fr: "Material Symbols (Google)", de: "Material Symbols (Google)", it: "Material Symbols (Google)", es: "Material Symbols (Google)" },
  "credits.materialSymbols.desc": { en: "Icon font used throughout the app", fr: "Police d'icônes utilisée dans toute l'application", de: "In der gesamten App verwendete Icon-Schriftart", it: "Font di icone usato in tutta l'app", es: "Fuente de iconos usada en toda la aplicación" },
  "credits.capacitor.name": { en: "Capacitor (Ionic)", fr: "Capacitor (Ionic)", de: "Capacitor (Ionic)", it: "Capacitor (Ionic)", es: "Capacitor (Ionic)" },
  "credits.capacitor.desc": { en: "Android app runtime", fr: "Moteur d'exécution de l'app Android", de: "Laufzeitumgebung der Android-App", it: "Runtime dell'app Android", es: "Entorno de ejecución de la app Android" },
  "credits.capacitorZeroconf.name": { en: "capacitor-zeroconf", fr: "capacitor-zeroconf", de: "capacitor-zeroconf", it: "capacitor-zeroconf", es: "capacitor-zeroconf" },
  "credits.capacitorZeroconf.desc": { en: "Local network server discovery (Android)", fr: "Découverte du serveur sur le réseau local (Android)", de: "Serversuche im lokalen Netzwerk (Android)", it: "Rilevamento del server sulla rete locale (Android)", es: "Descubrimiento del servidor en la red local (Android)" },
  "chrome.discover": { en: "Discover", fr: "Découvrir", de: "Entdecken", it: "Scopri", es: "Descubrir" },
  "chrome.discovering": { en: "Scanning the local network…", fr: "Recherche sur le réseau local…", de: "Lokales Netzwerk wird durchsucht…", it: "Scansione della rete locale…", es: "Buscando en la red local…" },
  "chrome.discoverNone": { en: "No server found.", fr: "Aucun serveur trouvé.", de: "Kein Server gefunden.", it: "Nessun server trovato.", es: "No se encontró ningún servidor." },

  // ---- imagelayer.js: shared image/stats block ----------------------------
  "imagelayer.dimensions": { en: "Dimensions", fr: "Dimensions", de: "Abmessungen", it: "Dimensioni", es: "Dimensiones" },
  "imagelayer.focus": { en: "Focus", fr: "Mise au point", de: "Fokus", it: "Messa a fuoco", es: "Enfoque" },
  "imagelayer.statistics": { en: "Statistics", fr: "Statistiques", de: "Statistik", it: "Statistiche", es: "Estadísticas" },
  "imagelayer.astrometry": { en: "Astrometry", fr: "Astrométrie", de: "Astrometrie", it: "Astrometria", es: "Astrometría" },
  "imagelayer.imageStats": { en: "Image stats", fr: "Statistiques de l'image", de: "Bildstatistik", it: "Statistiche immagine", es: "Estadísticas de la imagen" },
  "imagelayer.stats": { en: "Stats", fr: "Stats", de: "Statistik", it: "Statistiche", es: "Estadísticas" },
  "imagelayer.histogram": { en: "Histogram", fr: "Histogramme", de: "Histogramm", it: "Istogramma", es: "Histograma" },
  "imagelayer.channelR": { en: "R", fr: "R", de: "R", it: "R", es: "R" },
  "imagelayer.channelG": { en: "G", fr: "V", de: "G", it: "V", es: "V" },
  "imagelayer.channelB": { en: "B", fr: "B", de: "B", it: "B", es: "A" },
  "imagelayer.channelValue": { en: "Value", fr: "Valeur", de: "Wert", it: "Valore", es: "Valor" },
  "imagelayer.noAlternates": { en: "No image yet", fr: "Aucune image pour l'instant", de: "Noch kein Bild", it: "Nessuna immagine disponibile", es: "Aún no hay imagen" },
  "imagelayer.sequenceImage": { en: "Sequence image", fr: "Image de la séquence", de: "Sequenzbild", it: "Immagine della sequenza", es: "Imagen de la secuencia" },

  // ---- views.js: modbar system entries, login, controller ----------------
  "views.logs": { en: "Logs", fr: "Journaux", de: "Protokolle", it: "Log", es: "Registros" },
  "views.connectionSettings": { en: "Connection & settings", fr: "Connexion et réglages", de: "Verbindung & Einstellungen", it: "Connessione e impostazioni", es: "Conexión y ajustes" },
  "views.loginRequired": { en: "Login required", fr: "Connexion requise", de: "Anmeldung erforderlich", it: "Accesso richiesto", es: "Inicio de sesión requerido" },
  "views.loginRequiresAuth": { en: "This server requires authentication (grant-client = -1).", fr: "Ce serveur nécessite une authentification (grant-client = -1).", de: "Dieser Server erfordert eine Authentifizierung (grant-client = -1).", it: "Questo server richiede l'autenticazione (grant-client = -1).", es: "Este servidor requiere autenticación (grant-client = -1)." },
  "views.user": { en: "User", fr: "Utilisateur", de: "Benutzer", it: "Utente", es: "Usuario" },
  "views.password": { en: "Password", fr: "Mot de passe", de: "Passwort", it: "Password", es: "Contraseña" },
  "views.userPlaceholder": { en: "user", fr: "utilisateur", de: "Benutzer", it: "utente", es: "usuario" },
  "views.passwordPlaceholder": { en: "password", fr: "mot de passe", de: "Passwort", it: "password", es: "contraseña" },
  "views.serverLoad": { en: "Server load", fr: "Charge serveur", de: "Serverlast", it: "Carico server", es: "Carga del servidor" },
  "views.cpuLabel": { en: "CPU (1/5/15m)", fr: "CPU (1/5/15 min)", de: "CPU (1/5/15 Min)", it: "CPU (1/5/15 min)", es: "CPU (1/5/15 min)" },
  "views.ramLabel": { en: "RAM", fr: "RAM", de: "RAM", it: "RAM", es: "RAM" },
  "views.modulesPanelTitle": { en: "Modules & configurations", fr: "Modules et configurations", de: "Module und Konfigurationen", it: "Moduli e configurazioni", es: "Módulos y configuraciones" },
  "views.globalDatastoreOverviewTab": { en: "Overview", fr: "Présentation", de: "Übersicht", it: "Panoramica", es: "Resumen" },
  "views.globalDatastoreOverviewText": { en: "GlobalDatastore centralizes this backend's general configuration: optics, equipment, observing locations. The following sections also group everything specific to this backend - the INDI server, loaded modules, profiles/configurations, the setup wizard - complementary to the \"client\" settings (connection, language) that stay in the general Settings.", fr: "GlobalDatastore centralise la configuration générale de ce backend : optiques, matériel, lieux d'observation. Les sections suivantes regroupent aussi tout ce qui est propre à ce backend - serveur INDI, modules chargés, profils/configurations, assistant de configuration - complémentaire des réglages \"client\" (connexion, langue) qui restent dans les Settings généraux.", de: "GlobalDatastore zentralisiert die allgemeine Konfiguration dieses Backends: Optik, Ausrüstung, Beobachtungsorte. Die folgenden Bereiche fassen auch alles zusammen, was spezifisch für dieses Backend ist - INDI-Server, geladene Module, Profile/Konfigurationen, Einrichtungsassistent - ergänzend zu den \"Client\"-Einstellungen (Verbindung, Sprache), die in den allgemeinen Settings bleiben.", it: "GlobalDatastore centralizza la configurazione generale di questo backend: ottiche, attrezzatura, luoghi di osservazione. Le sezioni seguenti raggruppano anche tutto ciò che è specifico di questo backend - server INDI, moduli caricati, profili/configurazioni, assistente di configurazione - complementare alle impostazioni \"client\" (connessione, lingua) che restano nelle Settings generali.", es: "GlobalDatastore centraliza la configuración general de este backend: ópticas, equipo, ubicaciones de observación. Las siguientes secciones también agrupan todo lo específico de este backend - servidor INDI, módulos cargados, perfiles/configuraciones, asistente de configuración - complementario a los ajustes \"cliente\" (conexión, idioma) que permanecen en los Settings generales." },
  "views.globalDatastoreWizardHint": { en: "New here? The setup wizard walks you through it.", fr: "Nouveau ici ? L'assistant de configuration vous guide pas à pas.", de: "Neu hier? Der Einrichtungsassistent führt Sie Schritt für Schritt.", it: "Nuovo qui? L'assistente di configurazione ti guida passo dopo passo.", es: "¿Nuevo aquí? El asistente de configuración le guía paso a paso." },
  "views.globalDatastoreModulesTab": { en: "Modules & profiles", fr: "Modules et profils", de: "Module & Profile", it: "Moduli e profili", es: "Módulos y perfiles" },
  "views.globalDatastoreConfigGridsTab": { en: "Equipments, optics & locations", fr: "Équipements, optiques & lieux", de: "Ausrüstung, Optik & Standorte", it: "Attrezzature, ottiche e luoghi", es: "Equipos, ópticas y ubicaciones" },
  "views.globalDatastoreFilesTab": { en: "File export", fr: "Export de fichiers", de: "Dateiexport", it: "Esportazione file", es: "Exportación de archivos" },
  "views.globalDatastoreGroupSetup": { en: "Setup", fr: "Configuration", de: "Einrichtung", it: "Configurazione", es: "Configuración" },
  "views.globalDatastoreGroupManage": { en: "Manage", fr: "Gestion", de: "Verwaltung", it: "Gestione", es: "Gestión" },
  "views.globalDatastoreProfileNote": { en: "This module's own data (equipment, optics, locations above) is kept under a single profile - nothing to name, just Save to keep your latest changes. The configurations below are a different thing: named sets of which modules are loaded and which profile each one uses.", fr: "Les données propres à ce module (équipement, optiques, lieux ci-dessus) sont conservées dans un seul profil - rien à nommer, juste Enregistrer pour garder vos derniers changements. Les configurations ci-dessous sont autre chose : des ensembles nommés indiquant quels modules sont chargés et quel profil chacun utilise.", de: "Die eigenen Daten dieses Moduls (Ausrüstung, Optik, Standorte oben) werden in einem einzigen Profil gespeichert - nichts zu benennen, einfach Speichern, um Ihre letzten Änderungen zu behalten. Die Konfigurationen unten sind etwas anderes: benannte Sätze, welche Module geladen sind und welches Profil jedes davon verwendet.", it: "I dati propri di questo modulo (attrezzatura, ottiche, luoghi sopra) sono conservati in un unico profilo - niente da nominare, basta Salva per mantenere le ultime modifiche. Le configurazioni sotto sono un'altra cosa: insiemi con nome di quali moduli sono caricati e quale profilo usa ciascuno.", es: "Los datos propios de este módulo (equipo, ópticas, ubicaciones arriba) se guardan en un único perfil - nada que nombrar, solo Guardar para conservar sus últimos cambios. Las configuraciones de abajo son otra cosa: conjuntos con nombre de qué módulos están cargados y qué perfil usa cada uno." },
  "views.configurations": { en: "Configurations", fr: "Configurations", de: "Konfigurationen", it: "Configurazioni", es: "Configuraciones" },
  "views.loadedModules": { en: "Loaded modules", fr: "Modules chargés", de: "Geladene Module", it: "Moduli caricati", es: "Módulos cargados" },
  "views.loadAModule": { en: "Load a module", fr: "Charger un module", de: "Modul laden", it: "Carica un modulo", es: "Cargar un módulo" },
  "views.rescanLibraries": { en: "Rescan installed module libraries", fr: "Rescanner les bibliothèques de modules installées", de: "Installierte Modulbibliotheken erneut einlesen", it: "Ripeti la scansione delle librerie di moduli installate", es: "Volver a escanear las bibliotecas de módulos instaladas" },
  "views.configNamePlaceholder": { en: "configuration name", fr: "nom de la configuration", de: "Konfigurationsname", it: "nome configurazione", es: "nombre de la configuración" },
  "views.instanceLabelPlaceholder": { en: "instance label", fr: "libellé de l'instance", de: "Instanzbezeichnung", it: "etichetta istanza", es: "etiqueta de instancia" },
  "views.profileOptionalPlaceholder": { en: "profile (optional)", fr: "profil (optionnel)", de: "Profil (optional)", it: "profilo (opzionale)", es: "perfil (opcional)" },
  "views.login": { en: "Login", fr: "Connexion", de: "Anmelden", it: "Accedi", es: "Iniciar sesión" },
  "views.saveCurrentAs": { en: "Save current as…", fr: "Enregistrer sous…", de: "Aktuelle speichern als…", it: "Salva attuale come…", es: "Guardar actual como…" },
  "views.load": { en: "Load", fr: "Charger", de: "Laden", it: "Carica", es: "Cargar" },
  "views.deleteConfiguration": { en: "Delete configuration", fr: "Supprimer la configuration", de: "Konfiguration löschen", it: "Elimina configurazione", es: "Eliminar configuración" },
  "views.deleteConfigurationConfirm": { en: "Delete configuration {name}?", fr: "Supprimer la configuration {name} ?", de: "Konfiguration {name} löschen?", it: "Eliminare la configurazione {name}?", es: "¿Eliminar la configuración {name}?" },
  "views.kill": { en: "Kill", fr: "Arrêter", de: "Beenden", it: "Termina", es: "Detener" },
  "views.unloadConfirm": { en: "Unload {name}?", fr: "Décharger {name} ?", de: "{name} entladen?", it: "Scaricare {name}?", es: "¿Descargar {name}?" },
  "views.killAll": { en: "Kill all", fr: "Tout arrêter", de: "Alle beenden", it: "Termina tutti", es: "Detener todos" },
  "views.killAllConfirm": { en: "Unload all {count} loaded modules?", fr: "Décharger les {count} modules chargés ?", de: "Alle {count} geladenen Module entladen?", it: "Scaricare tutti i {count} moduli caricati?", es: "¿Descargar los {count} módulos cargados?" },
  "views.indiServerPrefix": { en: "INDI server — ", fr: "Serveur INDI — ", de: "INDI-Server — ", it: "Server INDI — ", es: "Servidor INDI — " },
  "views.enabled": { en: "enabled", fr: "activé", de: "aktiviert", it: "attivo", es: "activado" },
  "views.disabled": { en: "disabled", fr: "désactivé", de: "deaktiviert", it: "disattivato", es: "desactivado" },
  "views.indiServerManagedElsewhere": { en: "The INDI server is managed outside OST — nothing to do here.", fr: "Le serveur INDI est géré en dehors d'OST — rien à faire ici.", de: "Der INDI-Server wird außerhalb von OST verwaltet — hier ist nichts zu tun.", it: "Il server INDI è gestito fuori da OST — niente da fare qui.", es: "El servidor INDI se gestiona fuera de OST — no hay nada que hacer aquí." },
  "views.startServer": { en: "Start server", fr: "Démarrer le serveur", de: "Server starten", it: "Avvia server", es: "Iniciar servidor" },
  "views.stopServer": { en: "Stop server", fr: "Arrêter le serveur", de: "Server stoppen", it: "Ferma server", es: "Detener servidor" },
  "views.reload": { en: "Reload", fr: "Recharger", de: "Neu laden", it: "Ricarica", es: "Recargar" },
  "views.stop": { en: "Stop", fr: "Arrêter", de: "Stoppen", it: "Ferma", es: "Detener" },
  "views.connect": { en: "Connect", fr: "Connecter", de: "Verbinden", it: "Connetti", es: "Conectar" },
  "views.connectAll": { en: "Connect all", fr: "Tout connecter", de: "Alle verbinden", it: "Connetti tutti", es: "Conectar todos" },
  "views.disconnect": { en: "Disconnect", fr: "Déconnecter", de: "Trennen", it: "Disconnetti", es: "Desconectar" },
  "views.runningSuffix": { en: " ● running", fr: " ● en cours", de: " ● läuft", it: " ● in esecuzione", es: " ● en ejecución" },
  "views.activeIndiDrivers": { en: "Active drivers", fr: "Drivers actifs", de: "Aktive Treiber", it: "Driver attivi", es: "Controladores activos" },
  "views.start": { en: "Start", fr: "Démarrer", de: "Starten", it: "Avvia", es: "Iniciar" },
  "views.indiDriverSearchPlaceholder": { en: "Search a driver… (3+ characters)", fr: "Rechercher un driver… (3 caractères min.)", de: "Treiber suchen… (mind. 3 Zeichen)", it: "Cerca un driver… (3+ caratteri)", es: "Buscar un controlador… (3+ caracteres)" },
  "views.startIndiDriver": { en: "Start a driver", fr: "Démarrer un driver", de: "Treiber starten", it: "Avvia un driver", es: "Iniciar un controlador" },
  "views.loadIndiConfiguration": { en: "Load", fr: "Charger", de: "Laden", it: "Carica", es: "Cargar" },
  "views.loadIndiConfigurationTitle": { en: "Load a saved INDI driver configuration", fr: "Charger une configuration de drivers INDI sauvegardée", de: "Gespeicherte INDI-Treiberkonfiguration laden", it: "Carica una configurazione di driver INDI salvata", es: "Cargar una configuración de drivers INDI guardada" },
  "views.chooseIndiConfiguration": { en: "(choose)", fr: "(choisir)", de: "(auswählen)", it: "(scegli)", es: "(elegir)" },
  "views.noIndiConfigurationsYet": { en: "(none yet)", fr: "(aucune pour l'instant)", de: "(noch keine)", it: "(nessuna ancora)", es: "(ninguna aún)" },
  "views.indiProcesses": { en: "INDI processes", fr: "Processus INDI", de: "INDI-Prozesse", it: "Processi INDI", es: "Procesos INDI" },
  "views.indiProcessesTitle": { en: "INDI process taskmanager", fr: "Gestionnaire des processus INDI", de: "INDI-Prozessmanager", it: "Gestione processi INDI", es: "Gestor de procesos INDI" },
  "views.noIndiProcesses": { en: "No indiserver/indi_* process is currently running.", fr: "Aucun processus indiserver/indi_* en cours.", de: "Kein indiserver-/indi_*-Prozess läuft derzeit.", it: "Nessun processo indiserver/indi_* in esecuzione.", es: "No hay ningún proceso indiserver/indi_* en ejecución." },
  "views.killIndiProcessConfirm": { en: "Kill {binary} (PID {pid})?", fr: "Tuer {binary} (PID {pid}) ?", de: "{binary} (PID {pid}) beenden?", it: "Terminare {binary} (PID {pid})?", es: "¿Matar {binary} (PID {pid})?" },
  "views.scanKnownHardware": { en: "Scan connected hardware", fr: "Scanner le matériel connecté", de: "Angeschlossene Hardware scannen", it: "Scansiona hardware collegato", es: "Escanear hardware conectado" },
  "views.pairSerialDevices": { en: "Pair a serial device", fr: "Appairer un périphérique série", de: "Serielles Gerät zuordnen", it: "Abbina un dispositivo seriale", es: "Emparejar un dispositivo serie" },
  "views.serialPairingTitle": { en: "USB-serial device pairing", fr: "Appairage des périphériques série USB", de: "USB-Seriell-Geräte zuordnen", it: "Abbinamento dispositivi seriali USB", es: "Emparejamiento de dispositivos serie USB" },
  "views.serialPairingHint": { en: "A generic USB-serial adapter can't be identified on its own - pick the driver for each device below once, it will start automatically from then on.", fr: "Un adaptateur série USB générique ne peut pas être identifié tout seul - choisissez le driver de chaque appareil ci-dessous une fois, il démarrera automatiquement ensuite.", de: "Ein generischer USB-Seriell-Adapter lässt sich nicht von selbst erkennen - wählen Sie unten einmal den Treiber für jedes Gerät, danach startet er automatisch.", it: "Un adattatore seriale USB generico non può essere identificato da solo - scegli una volta il driver per ogni dispositivo qui sotto, poi partirà automaticamente.", es: "Un adaptador serie USB genérico no se puede identificar por sí solo - elige una vez el controlador de cada dispositivo abajo, luego arrancará automáticamente." },
  "views.noSerialDevices": { en: "No USB-serial device currently connected.", fr: "Aucun périphérique série USB actuellement connecté.", de: "Derzeit ist kein USB-Seriell-Gerät angeschlossen.", it: "Nessun dispositivo seriale USB attualmente collegato.", es: "No hay ningún dispositivo serie USB conectado actualmente." },
  "views.pairDevice": { en: "Pair", fr: "Appairer", de: "Zuordnen", it: "Abbina", es: "Emparejar" },
  "views.unpairDevice": { en: "Unpair", fr: "Désappairer", de: "Zuordnung aufheben", it: "Dissocia", es: "Desemparejar" },
  "views.confirmPairing": { en: "Confirm", fr: "Confirmer", de: "Bestätigen", it: "Conferma", es: "Confirmar" },
  "views.logSourceAll": { en: "All", fr: "Tous", de: "Alle", it: "Tutti", es: "Todos" },
  "views.logSourceNone": { en: "None", fr: "Aucun", de: "Keine", it: "Nessuno", es: "Ninguno" },
  "views.logLevelAll": { en: "All levels", fr: "Tous les niveaux", de: "Alle Stufen", it: "Tutti i livelli", es: "Todos los niveles" },
  "views.logLevelInfo": { en: "Info and above", fr: "Info et plus", de: "Info und höher", it: "Info e superiori", es: "Info y superior" },
  "views.logLevelWarning": { en: "Warning and above", fr: "Avertissement et plus", de: "Warnung und höher", it: "Avviso e superiori", es: "Aviso y superior" },
  "views.logLevelError": { en: "Error and above", fr: "Erreur et plus", de: "Fehler und höher", it: "Errore e superiori", es: "Error y superior" },
  "views.logLevelCritical": { en: "Critical only", fr: "Critique seulement", de: "Nur kritisch", it: "Solo critico", es: "Solo crítico" },
  "views.logPurge": { en: "Purge logs", fr: "Purger les logs", de: "Logs löschen", it: "Elimina i log", es: "Purgar los registros" },
  "views.logPurgeModuleConfirm": { en: "Delete every logged message from {module}?", fr: "Supprimer tous les messages de log de {module} ?", de: "Alle protokollierten Nachrichten von {module} löschen?", it: "Eliminare tutti i messaggi di log di {module}?", es: "¿Eliminar todos los mensajes de registro de {module}?" },
  "views.logPurgeHint": { en: "Select which emitters to purge.", fr: "Sélectionnez les émetteurs à purger.", de: "Wählen Sie die zu löschenden Quellen aus.", it: "Seleziona gli emittenti da eliminare.", es: "Seleccione los emisores a purgar." },
  "views.logPurgeSelected": { en: "Purge selected", fr: "Purger la sélection", de: "Auswahl löschen", it: "Elimina selezionati", es: "Purgar seleccionados" },
  "views.current": { en: " (current)", fr: " (actuelle)", de: " (aktuell)", it: " (attuale)", es: " (actual)" },
  "views.moduleCountSuffix": { en: "module(s)", fr: "module(s)", de: "Modul(e)", it: "modulo/i", es: "módulo(s)" },
  "views.configModulesLabel": { en: "Modules", fr: "Modules", de: "Module", it: "Moduli", es: "Módulos" },
  "views.configIndiDriversLabel": { en: "INDI drivers", fr: "Drivers INDI", de: "INDI-Treiber", it: "Driver INDI", es: "Controladores INDI" },
  "views.configNoIndiDrivers": { en: "(none)", fr: "(aucun)", de: "(keine)", it: "(nessuno)", es: "(ninguno)" },

  // ---- views.js: home dashboard (one read-only card per loaded module) ---
  "views.home": { en: "Home", fr: "Accueil", de: "Start", it: "Home", es: "Inicio" },
  "views.switchBackend": { en: "Switch server", fr: "Changer de serveur", de: "Server wechseln", it: "Cambia server", es: "Cambiar de servidor" },
  "views.noModuleLoaded": { en: "No module loaded.", fr: "Aucun module chargé.", de: "Kein Modul geladen.", it: "Nessun modulo caricato.", es: "No hay ningún módulo cargado." },
  "views.homeGeneric": { en: "Click to open", fr: "Cliquer pour ouvrir", de: "Zum Öffnen klicken", it: "Clicca per aprire", es: "Clic para abrir" },
  "views.homeHfr": { en: "HFR", fr: "HFR", de: "HFR", it: "HFR", es: "HFR" },
  "views.homePosition": { en: "Position", fr: "Position", de: "Position", it: "Posizione", es: "Posición" },
  "views.homeProgress": { en: "Progress", fr: "Progression", de: "Fortschritt", it: "Avanzamento", es: "Progreso" },
  "views.homeRemaining": { en: "Remaining", fr: "Restant", de: "Verbleibend", it: "Rimanente", es: "Restante" },
  "views.homeExposure": { en: "Exposure", fr: "Exposition", de: "Belichtung", it: "Esposizione", es: "Exposición" },
  "views.homeTarget": { en: "Target", fr: "Cible", de: "Ziel", it: "Obiettivo", es: "Objetivo" },
  "views.homeDragHint": { en: "Drag to reorder", fr: "Glisser pour réorganiser", de: "Ziehen zum Anordnen", it: "Trascina per riordinare", es: "Arrastrar para reordenar" },

  // ---- templates/navigator.js: the planetarium screen ---------------------
  "navigator.tapToSelect": { en: "Tap a star or object on the sky to select it.", fr: "Touchez une étoile ou un objet du ciel pour le sélectionner.", de: "Tippen Sie auf einen Stern oder ein Objekt am Himmel, um es auszuwählen.", it: "Tocca una stella o un oggetto del cielo per selezionarlo.", es: "Toque una estrella u objeto del cielo para seleccionarlo." },
  "navigator.addMosaicToPlanner": { en: "Add mosaic to planner", fr: "Ajouter la mosaïque au planificateur", de: "Mosaik zum Planer hinzufügen", it: "Aggiungi mosaico al pianificatore", es: "Añadir mosaico al planificador" },
  "navigator.mosaicNoFov": { en: "Sensor field of view not available yet (camera/optics not configured)", fr: "Champ du capteur indisponible (caméra/optique non configurée)", de: "Sensor-Gesichtsfeld noch nicht verfügbar (Kamera/Optik nicht konfiguriert)", it: "Campo del sensore non disponibile (fotocamera/ottica non configurata)", es: "Campo del sensor no disponible (cámara/óptica no configurada)" },
  "navigator.chooseSequencerProfile": { en: "Choose a sequencer profile", fr: "Choisir un profil de séquenceur", de: "Sequenzer-Profil wählen", it: "Scegli un profilo del sequencer", es: "Elige un perfil de secuenciador" },
  "navigator.sendToPlanner": { en: "Send", fr: "Envoyer", de: "Senden", it: "Invia", es: "Enviar" },
  "navigator.star": { en: "Star", fr: "Étoile", de: "Stern", it: "Stella", es: "Estrella" },
  "navigator.dso": { en: "DSO", fr: "OCP", de: "DSO", it: "OCP", es: "OCP" },
  "navigator.point": { en: "Point", fr: "Point", de: "Punkt", it: "Punto", es: "Punto" },
  "navigator.magPrefix": { en: "mag ", fr: "mag ", de: "mag ", it: "mag ", es: "mag " },
  "navigator.constellations": { en: "Constellations", fr: "Constellations", de: "Sternbilder", it: "Costellazioni", es: "Constelaciones" },
  "navigator.cardinalPoints": { en: "Cardinal points", fr: "Points cardinaux", de: "Himmelsrichtungen", it: "Punti cardinali", es: "Puntos cardinales" },
  "navigator.messierObjects": { en: "Messier objects", fr: "Objets Messier", de: "Messier-Objekte", it: "Oggetti Messier", es: "Objetos Messier" },
  "navigator.planets": { en: "Planets", fr: "Planètes", de: "Planeten", it: "Pianeti", es: "Planetas" },
  "navigator.trueHorizon": { en: "True horizon", fr: "Horizon réel", de: "Wahrer Horizont", it: "Orizzonte reale", es: "Horizonte real" },
  "navigator.equatorialGrid": { en: "Equatorial grid", fr: "Grille équatoriale", de: "Äquatorialgitter", it: "Griglia equatoriale", es: "Cuadrícula ecuatorial" },
  "navigator.azimuthalGrid": { en: "Azimuthal grid", fr: "Grille azimutale", de: "Azimutalgitter", it: "Griglia azimutale", es: "Cuadrícula azimutal" },
  "navigator.meridian": { en: "Meridian", fr: "Méridien", de: "Meridian", it: "Meridiano", es: "Meridiano" },
  "navigator.mountPosition": { en: "Telescope position", fr: "Position du télescope", de: "Teleskopposition", it: "Posizione del telescopio", es: "Posición del telescopio" },
  "navigator.sensorFov": { en: "Sensor field of view", fr: "Champ du capteur", de: "Sensor-Gesichtsfeld", it: "Campo del sensore", es: "Campo del sensor" },
  "navigator.milkyWay": { en: "Milky Way", fr: "Voie lactée", de: "Milchstraße", it: "Via Lattea", es: "Vía Láctea" },
  "navigator.ecliptic": { en: "Ecliptic", fr: "Écliptique", de: "Ekliptik", it: "Eclittica", es: "Eclíptica" },
  "navigator.objectNames": { en: "Object names", fr: "Noms des objets", de: "Objektnamen", it: "Nomi degli oggetti", es: "Nombres de objetos" },
  "navigator.sensorImage": { en: "Captured image in frame", fr: "Image capturée dans le cadre", de: "Aufgenommenes Bild im Rahmen", it: "Immagine catturata nel riquadro", es: "Imagen capturada en el marco" },
  "navigator.dayMode": { en: "Day mode", fr: "Mode jour", de: "Tagmodus", it: "Modalità giorno", es: "Modo día" },
  "navigator.hipsBackground": { en: "HiPS sky background", fr: "Fond de ciel HiPS", de: "HiPS-Himmelshintergrund", it: "Sfondo cielo HiPS", es: "Fondo de cielo HiPS" },
  "navigator.hipsBackgroundFailed": { en: "HiPS background failed to load", fr: "Le fond de ciel HiPS n'a pas pu se charger", de: "HiPS-Hintergrund konnte nicht geladen werden", it: "Impossibile caricare lo sfondo HiPS", es: "No se pudo cargar el fondo HiPS" },
  "navigator.mosaicDefinition": { en: "Mosaic definition", fr: "Définition de mosaïque", de: "Mosaik-Definition", it: "Definizione mosaico", es: "Definición de mosaico" },
  "navigator.mosaicRows": { en: "Rows", fr: "Lignes", de: "Zeilen", it: "Righe", es: "Filas" },
  "navigator.mosaicCols": { en: "Columns", fr: "Colonnes", de: "Spalten", it: "Colonne", es: "Columnas" },
  "navigator.mosaicOverlap": { en: "Overlap", fr: "Recouvrement", de: "Überlappung", it: "Sovrapposizione", es: "Solapamiento" },
  "navigator.stereographic": { en: "Stereographic projection", fr: "Projection stéréographique", de: "Stereografische Projektion", it: "Proiezione stereografica", es: "Proyección estereográfica" },
  "navigator.catalogDepth": { en: "Star catalog", fr: "Catalogue d'étoiles", de: "Sternkatalog", it: "Catalogo stellare", es: "Catálogo de estrellas" },
  "navigator.catalogDepth.light": { en: "Light (mag ≤ 6.5, ~8.9k stars)", fr: "Léger (mag ≤ 6,5, ~8,9k étoiles)", de: "Leicht (mag ≤ 6,5, ~8.900 Sterne)", it: "Leggero (mag ≤ 6,5, ~8,9k stelle)", es: "Ligero (mag ≤ 6,5, ~8,9k estrellas)" },
  "navigator.catalogDepth.deep": { en: "Deep (mag ≤ 8, ~41k stars)", fr: "Profond (mag ≤ 8, ~41k étoiles)", de: "Tief (mag ≤ 8, ~41.000 Sterne)", it: "Profondo (mag ≤ 8, ~41k stelle)", es: "Profundo (mag ≤ 8, ~41k estrellas)" },
  "navigator.catalogDepth.full": { en: "Full (Hipparcos, ~118k stars)", fr: "Complet (Hipparcos, ~118k étoiles)", de: "Vollständig (Hipparcos, ~118.000 Sterne)", it: "Completo (Hipparcos, ~118k stelle)", es: "Completo (Hipparcos, ~118k estrellas)" },
  "navigator.catalogDepth.lightShort": { en: "Light", fr: "Léger", de: "Leicht", it: "Leggero", es: "Ligero" },
  "navigator.catalogDepth.deepShort": { en: "Deep", fr: "Profond", de: "Tief", it: "Profondo", es: "Profundo" },
  "navigator.catalogDepth.fullShort": { en: "Full", fr: "Complet", de: "Vollständig", it: "Completo", es: "Completo" },
  "navigator.zoom": { en: "Zoom", fr: "Zoom", de: "Zoom", it: "Zoom", es: "Zoom" },
  "navigator.displaySettings": { en: "Display settings", fr: "Réglages d'affichage", de: "Anzeigeeinstellungen", it: "Impostazioni di visualizzazione", es: "Ajustes de visualización" },
  "navigator.settingsQuicknav": { en: "Settings", fr: "Réglages", de: "Einstellungen", it: "Impostazioni", es: "Ajustes" },
  "navigator.centerOnMount": { en: "Center on mount", fr: "Centrer sur la monture", de: "Auf Montierung zentrieren", it: "Centra sulla montatura", es: "Centrar en la montura" },
  "navigator.lockOnMount": { en: "Lock on mount", fr: "Verrouiller sur la monture", de: "Auf Montierung verriegeln", it: "Blocca sulla montatura", es: "Bloquear en la montura" },
  "navigator.unlockMount": { en: "Unlock", fr: "Déverrouiller", de: "Entriegeln", it: "Sblocca", es: "Desbloquear" },
  "navigator.search": { en: "Search", fr: "Recherche", de: "Suche", it: "Ricerca", es: "Búsqueda" },
  "navigator.loadFromFile": { en: "Load from file", fr: "Charger depuis un fichier", de: "Aus Datei laden", it: "Carica da file", es: "Cargar desde archivo" },
  "navigator.searchPlaceholder": { en: "Object name...", fr: "Nom de l'objet...", de: "Objektname...", it: "Nome dell'oggetto...", es: "Nombre del objeto..." },
  "navigator.searchLaunch": { en: "Search", fr: "Rechercher", de: "Suchen", it: "Cerca", es: "Buscar" },
  "navigator.searchCatalogsBtn": { en: "Catalogs to search", fr: "Catalogues à interroger", de: "Zu durchsuchende Kataloge", it: "Cataloghi da cercare", es: "Catálogos a buscar" },
  "navigator.searchNoResults": { en: "No results", fr: "Aucun résultat", de: "Keine Ergebnisse", it: "Nessun risultato", es: "Sin resultados" },
  "navigator.searchColName": { en: "Name", fr: "Nom", de: "Name", it: "Nome", es: "Nombre" },
  "navigator.searchColCatalog": { en: "Catalog", fr: "Catalogue", de: "Katalog", it: "Catalogo", es: "Catálogo" },
  "navigator.searchColCoords": { en: "Coordinates", fr: "Coordonnées", de: "Koordinaten", it: "Coordinate", es: "Coordenadas" },
  "navigator.searchColMag": { en: "Mag", fr: "Mag", de: "Mag", it: "Mag", es: "Mag" },
  "navigator.searchCatalogsTitle": { en: "Search catalogs", fr: "Catalogues de recherche", de: "Suchkataloge", it: "Cataloghi di ricerca", es: "Catálogos de búsqueda" },
  "navigator.searchLocalCatalogsLabel": { en: "Local (built into the app)", fr: "Locaux (intégrés à l'application)", de: "Lokal (in der App enthalten)", it: "Locali (integrati nell'app)", es: "Locales (integrados en la app)" },
  "navigator.searchBackendCatalogsLabel": { en: "Hosted on the server", fr: "Hébergés sur le serveur", de: "Auf dem Server gehostet", it: "Ospitati sul server", es: "Alojados en el servidor" },
  "navigator.searchCatalog.stars": { en: "Stars", fr: "Étoiles", de: "Sterne", it: "Stelle", es: "Estrellas" },
  "navigator.searchCatalog.messier": { en: "Messier", fr: "Messier", de: "Messier", it: "Messier", es: "Messier" },
  "navigator.searchCatalog.planets": { en: "Planets", fr: "Planètes", de: "Planeten", it: "Pianeti", es: "Planetas" },
  "navigator.searchCatalog.backend": { en: "Backend", fr: "Backend", de: "Backend", it: "Backend", es: "Backend" },
  "navigator.nowBtn": { en: "Now", fr: "Maintenant", de: "Jetzt", it: "Adesso", es: "Ahora" },
  "navigator.rise": { en: "Rise", fr: "Lever", de: "Aufgang", it: "Levata", es: "Salida" },
  "navigator.transit": { en: "Meridian passage", fr: "Passage méridien", de: "Meridiandurchgang", it: "Passaggio al meridiano", es: "Paso meridiano" },
  "navigator.set": { en: "Set", fr: "Coucher", de: "Untergang", it: "Tramonto", es: "Puesta" },
  "navigator.maxAltitude": { en: "Max altitude", fr: "Hauteur maximale", de: "Max. Höhe", it: "Altezza massima", es: "Altura máxima" },
  "navigator.airmassAtTransit": { en: "Airmass at transit", fr: "Masse d'air au passage", de: "Luftmasse beim Durchgang", it: "Massa d'aria al passaggio", es: "Masa de aire en el paso" },

  // ---- templates/parkmanager.js ---------------------------------------------
  "parkmanager.tracking": { en: "Tracking", fr: "Suivi", de: "Nachführung", it: "Inseguimento", es: "Seguimiento" },

  // ---- mountcontrolpanel.js --------------------------------------------------
  "mountcontrols.title": { en: "Mount controls", fr: "Contrôles monture", de: "Montierungssteuerung", it: "Controlli montatura", es: "Controles de montura" },
  "mountcontrols.advanced": { en: "Advanced", fr: "Avancé", de: "Erweitert", it: "Avanzate", es: "Avanzado" },
  "mountcontrols.tracking": { en: "Tracking", fr: "Suivi", de: "Nachführung", it: "Inseguimento", es: "Seguimiento" },
  "mountcontrols.pierSide": { en: "Pier side", fr: "Côté du pilier", de: "Säulenseite", it: "Lato colonna", es: "Lado del pilar" },
  "mountcontrols.pierWest": { en: "West (pointing east)", fr: "Ouest (pointant à l'est)", de: "West (zeigt nach Osten)", it: "Ovest (punta a est)", es: "Oeste (apunta al este)" },
  "mountcontrols.pierEast": { en: "East (pointing west)", fr: "Est (pointant à l'ouest)", de: "Ost (zeigt nach Westen)", it: "Est (punta a ovest)", es: "Este (apunta al oeste)" },

  // ---- focuscontrolpanel.js --------------------------------------------------
  "focuscontrols.title": { en: "Focuser controls", fr: "Contrôles focuser", de: "Fokussteuerung", it: "Controlli focheggiatore", es: "Controles de enfocador" },
  "focuscontrols.advanced": { en: "Advanced", fr: "Avancé", de: "Erweitert", it: "Avanzate", es: "Avanzado" },

  // ---- filtercontrolpanel.js --------------------------------------------------
  "filtercontrols.title": { en: "Filter wheel controls", fr: "Contrôles roue à filtres", de: "Filterradsteuerung", it: "Controlli ruota portafiltri", es: "Controles de rueda de filtros" },

  // ---- cameracontrolpanel.js --------------------------------------------------
  "cameracontrols.title": { en: "Camera controls", fr: "Contrôles caméra", de: "Kamerasteuerung", it: "Controlli camera", es: "Controles de cámara" },

  // ---- templates/focus.js --------------------------------------------------
  "focus.focusCurve": { en: "Focus curve", fr: "Courbe de mise au point", de: "Fokuskurve", it: "Curva di messa a fuoco", es: "Curva de enfoque" },
  "focus.tilt": { en: "Tilt", fr: "Tilt", de: "Tilt", it: "Tilt", es: "Tilt" },

  // ---- templates/inspector.js -----------------------------------------------
  "inspector.maps": { en: "Analysis maps", fr: "Cartes d'analyse", de: "Analysekarten", it: "Mappe di analisi", es: "Mapas de análisis" },

  // ---- templates/guider.js -------------------------------------------------
  "guider.sessionValues": { en: "Session values", fr: "Valeurs de la session", de: "Sitzungswerte", it: "Valori della sessione", es: "Valores de la sesión" },
  "guider.guiding": { en: "Guiding", fr: "Guidage", de: "Nachführung", it: "Guida", es: "Guiado" },
  "guider.drift": { en: "Drift", fr: "Dérive", de: "Drift", it: "Deriva", es: "Deriva" },
  "guider.pulse": { en: "Pulse", fr: "Impulsion", de: "Impuls", it: "Impulso", es: "Impulso" },
  "guider.snr": { en: "SNR", fr: "RSB", de: "SNR", it: "SNR", es: "SNR" },

  // ---- templates/monitor.js --------------------------------------------------
  "monitor.graph": { en: "Session graph", fr: "Graphique de session", de: "Sitzungsdiagramm", it: "Grafico sessione", es: "Gráfico de sesión" },
  "monitor.status": { en: "Status", fr: "Statut", de: "Status", it: "Stato", es: "Estado" },
  "monitor.rms": { en: "Guide RMS", fr: "RMS guidage", de: "Guiding-RMS", it: "RMS guida", es: "RMS de guiado" },
  "monitor.snr": { en: "SNR", fr: "RSB", de: "SNR", it: "SNR", es: "SNR" },
  "monitor.imageHfr": { en: "Image HFR", fr: "HFR image", de: "Bild-HFR", it: "HFR immagine", es: "HFR de imagen" },
  "monitor.focusHfr": { en: "Focus HFR", fr: "HFR focus", de: "Fokus-HFR", it: "HFR fuoco", es: "HFR de enfoque" },

  // ---- sky-engine.js: Sun/Moon/planet labels drawn on the sky dome --------
  "sky.sun": { en: "Sun", fr: "Soleil", de: "Sonne", it: "Sole", es: "Sol" },
  "sky.moon": { en: "Moon", fr: "Lune", de: "Mond", it: "Luna", es: "Luna" },
  "sky.mercury": { en: "Mercury", fr: "Mercure", de: "Merkur", it: "Mercurio", es: "Mercurio" },
  "sky.venus": { en: "Venus", fr: "Vénus", de: "Venus", it: "Venere", es: "Venus" },
  "sky.mars": { en: "Mars", fr: "Mars", de: "Mars", it: "Marte", es: "Marte" },
  "sky.jupiter": { en: "Jupiter", fr: "Jupiter", de: "Jupiter", it: "Giove", es: "Júpiter" },
  "sky.saturn": { en: "Saturn", fr: "Saturne", de: "Saturn", it: "Saturno", es: "Saturno" },

  // ---- wizard.js: setup wizard (issue #238) -------------------------------
  "wizard.title": { en: "Setup wizard", fr: "Assistant de configuration", de: "Einrichtungsassistent", it: "Assistente di configurazione", es: "Asistente de configuración" },
  "wizard.back": { en: "Back", fr: "Précédent", de: "Zurück", it: "Precedente", es: "Anterior" },
  "wizard.next": { en: "Next", fr: "Suivant", de: "Weiter", it: "Avanti", es: "Siguiente" },
  "wizard.finish": { en: "Finish", fr: "Terminer", de: "Fertigstellen", it: "Termina", es: "Finalizar" },
  "wizard.add": { en: "Add", fr: "Ajouter", de: "Hinzufügen", it: "Aggiungi", es: "Añadir" },
  "wizard.fullscreen": { en: "Fullscreen", fr: "Plein écran", de: "Vollbild", it: "Schermo intero", es: "Pantalla completa" },
  "wizard.exitFullscreen": { en: "Exit fullscreen", fr: "Quitter le plein écran", de: "Vollbild verlassen", it: "Esci da schermo intero", es: "Salir de pantalla completa" },
  "wizard.step.name": { en: "Name", fr: "Nom", de: "Name", it: "Nome", es: "Nombre" },
  "wizard.step.camera": { en: "Camera", fr: "Caméra", de: "Kamera", it: "Camera", es: "Cámara" },
  "wizard.step.mount": { en: "Mount", fr: "Monture", de: "Montierung", it: "Montatura", es: "Montura" },
  "wizard.step.filter": { en: "Filter wheel", fr: "Roue à filtres", de: "Filterrad", it: "Ruota portafiltri", es: "Rueda de filtros" },
  "wizard.step.focuser": { en: "Focuser", fr: "Focuser", de: "Fokussierer", it: "Focheggiatore", es: "Enfocador" },
  "wizard.step.guidecamera": { en: "Guide camera", fr: "Caméra de guidage", de: "Leitkamera", it: "Camera di guida", es: "Cámara guía" },
  "wizard.step.guiding": { en: "Guiding", fr: "Guidage", de: "Guiding", it: "Guida", es: "Guiado" },
  "wizard.step.gps": { en: "GPS", fr: "GPS", de: "GPS", it: "GPS", es: "GPS" },
  "wizard.step.location": { en: "Location", fr: "Lieu", de: "Standort", it: "Luogo", es: "Ubicación" },
  "wizard.step.save": { en: "Save", fr: "Enregistrer", de: "Speichern", it: "Salva", es: "Guardar" },
  "wizard.name.intro": { en: "Give this hardware setup a name - it will prefix the modules it creates.", fr: "Donnez un nom à cette configuration matérielle - il préfixera les modules qu'elle crée.", de: "Geben Sie dieser Hardware-Einrichtung einen Namen - er wird den davon erzeugten Modulen vorangestellt.", it: "Dai un nome a questa configurazione hardware - prefisserà i moduli che crea.", es: "Dé un nombre a esta configuración de hardware - prefijará los módulos que cree." },
  "wizard.name.placeholder": { en: "e.g. Main setup", fr: "ex. Setup principal", de: "z. B. Hauptaufbau", it: "es. Setup principale", es: "p. ej. Setup principal" },
  "wizard.name.taken": { en: "This name is already used by another equipment set.", fr: "Ce nom est déjà utilisé par un autre jeu d'équipement.", de: "Dieser Name wird bereits von einem anderen Ausrüstungssatz verwendet.", it: "Questo nome è già usato da un altro set di attrezzatura.", es: "Este nombre ya lo usa otro conjunto de equipo." },
  "wizard.camera.intro": { en: "Pick the INDI driver for your main camera.", fr: "Choisissez le pilote INDI de votre caméra principale.", de: "Wählen Sie den INDI-Treiber Ihrer Hauptkamera.", it: "Scegli il driver INDI della tua camera principale.", es: "Elija el controlador INDI de su cámara principal." },
  "wizard.camera.opticIntro": { en: "Characteristics of the optic used with this camera:", fr: "Caractéristiques de l'optique utilisée avec cette caméra :", de: "Eigenschaften der mit dieser Kamera verwendeten Optik:", it: "Caratteristiche dell'ottica usata con questa camera:", es: "Características del óptico usado con esta cámara:" },
  "wizard.mount.intro": { en: "Pick the INDI driver for your mount.", fr: "Choisissez le pilote INDI de votre monture.", de: "Wählen Sie den INDI-Treiber Ihrer Montierung.", it: "Scegli il driver INDI della tua montatura.", es: "Elija el controlador INDI de su montura." },
  "wizard.filter.intro": { en: "Do you have a filter wheel?", fr: "Avez-vous une roue à filtres ?", de: "Haben Sie ein Filterrad?", it: "Hai una ruota portafiltri?", es: "¿Tiene una rueda de filtros?" },
  "wizard.filter.add": { en: "Add a filter wheel", fr: "Ajouter une roue à filtres", de: "Filterrad hinzufügen", it: "Aggiungi una ruota portafiltri", es: "Añadir una rueda de filtros" },
  "wizard.focuser.intro": { en: "Do you have a motorized focuser?", fr: "Avez-vous une mise au point motorisée (focuser) ?", de: "Haben Sie einen motorisierten Fokussierer?", it: "Hai un focheggiatore motorizzato?", es: "¿Tiene un enfocador motorizado?" },
  "wizard.focuser.add": { en: "Add a focuser", fr: "Ajouter un focuser", de: "Fokussierer hinzufügen", it: "Aggiungi un focheggiatore", es: "Añadir un enfocador" },
  "wizard.guidecamera.intro": { en: "Do you have a separate guide camera?", fr: "Avez-vous une caméra de guidage séparée ?", de: "Haben Sie eine separate Leitkamera?", it: "Hai una camera di guida separata?", es: "¿Tiene una cámara guía independiente?" },
  "wizard.guidecamera.add": { en: "Add a guide camera", fr: "Ajouter une caméra de guidage", de: "Leitkamera hinzufügen", it: "Aggiungi una camera di guida", es: "Añadir una cámara guía" },
  "wizard.guidecamera.opticIntro": { en: "Characteristics of the guide scope:", fr: "Caractéristiques de la lunette guide :", de: "Eigenschaften des Leitrohrs:", it: "Caratteristiche del cannocchiale guida:", es: "Características del tubo guía:" },
  "wizard.guiding.intro": { en: "How are guiding corrections sent to the mount? Pick among already-connected devices.", fr: "Comment les corrections de guidage sont-elles envoyées à la monture ? Choisissez parmi les appareils déjà connectés.", de: "Wie werden Guiding-Korrekturen an die Montierung gesendet? Wählen Sie unter den bereits verbundenen Geräten.", it: "Come vengono inviate le correzioni di guida alla montatura? Scegli tra i dispositivi già connessi.", es: "¿Cómo se envían las correcciones de guiado a la montura? Elija entre los dispositivos ya conectados." },
  "wizard.guiding.startDedicated": { en: "None of these? Start a dedicated guiding (ST4) interface.", fr: "Aucun de ces appareils ? Démarrez une interface de guidage (ST4) dédiée.", de: "Keines davon? Starten Sie eine eigene Guiding-Schnittstelle (ST4).", it: "Nessuno di questi? Avvia un'interfaccia di guida (ST4) dedicata.", es: "¿Ninguno de estos? Inicie una interfaz de guiado (ST4) dedicada." },
  "wizard.gps.intro": { en: "Do you have a GPS?", fr: "Avez-vous un GPS ?", de: "Haben Sie ein GPS?", it: "Hai un GPS?", es: "¿Tiene un GPS?" },
  "wizard.gps.add": { en: "Add a GPS", fr: "Ajouter un GPS", de: "GPS hinzufügen", it: "Aggiungi un GPS", es: "Añadir un GPS" },
  "wizard.device.searchHint": { en: "Search and start the matching driver (3 characters minimum).", fr: "Recherchez et démarrez le pilote correspondant (3 caractères minimum).", de: "Suchen und starten Sie den passenden Treiber (mindestens 3 Zeichen).", it: "Cerca e avvia il driver corrispondente (minimo 3 caratteri).", es: "Busque e inicie el controlador correspondiente (mínimo 3 caracteres)." },
  "wizard.optic.createNew": { en: "— Create a new optic —", fr: "— Créer une nouvelle optique —", de: "— Neue Optik erstellen —", it: "— Crea una nuova ottica —", es: "— Crear una nueva óptica —" },
  "wizard.save.useShort": { en: "Use {name} instead", fr: "Utiliser {name} à la place", de: "Stattdessen {name} verwenden", it: "Usa invece {name}", es: "Usar {name} en su lugar" },
  "wizard.location.intro": { en: "Pick an existing location or create a new one (latitude, longitude, altitude). At least one is needed to continue.", fr: "Choisissez un lieu existant ou créez-en un nouveau (latitude, longitude, altitude). Au moins un est nécessaire pour continuer.", de: "Wählen Sie einen vorhandenen Standort oder erstellen Sie einen neuen (Breite, Länge, Höhe). Mindestens einer ist erforderlich, um fortzufahren.", it: "Scegli un luogo esistente o creane uno nuovo (latitudine, longitudine, altitudine). È necessario almeno uno per continuare.", es: "Elija una ubicación existente o cree una nueva (latitud, longitud, altitud). Se necesita al menos una para continuar." },
  "wizard.location.add": { en: "New location", fr: "Nouveau lieu", de: "Neuer Standort", it: "Nuovo luogo", es: "Nueva ubicación" },
  "wizard.save.intro": { en: "Save this setup as a named configuration so it can be reloaded later.", fr: "Enregistrez cette configuration sous un nom pour pouvoir la recharger plus tard.", de: "Speichern Sie diese Einrichtung als benannte Konfiguration, um sie später erneut zu laden.", it: "Salva questa configurazione con un nome per poterla ricaricare in seguito.", es: "Guarde esta configuración con un nombre para poder volver a cargarla más tarde." },

  // ---- fileexport.js: webroot selection + zip export panel (controller.en.md#file-export) -
  "fileexport.foldersHeading": { en: "Folders", fr: "Dossiers", de: "Ordner", it: "Cartelle", es: "Carpetas" },
  "fileexport.filesHeading": { en: "Files", fr: "Fichiers", de: "Dateien", it: "File", es: "Archivos" },
  "fileexport.root": { en: "(root)", fr: "(racine)", de: "(Stamm)", it: "(radice)", es: "(raíz)" },
  "fileexport.emptyFolder": { en: "No files in this folder", fr: "Aucun fichier dans ce dossier", de: "Keine Dateien in diesem Ordner", it: "Nessun file in questa cartella", es: "No hay archivos en esta carpeta" },
  "fileexport.selectionCount": { en: "{count} selected", fr: "{count} sélectionné(s)", de: "{count} ausgewählt", it: "{count} selezionati", es: "{count} seleccionados" },
  "fileexport.clearSelection": { en: "Clear selection", fr: "Vider la sélection", de: "Auswahl löschen", it: "Svuota selezione", es: "Vaciar selección" },
  "fileexport.zipSelection": { en: "Zip selection", fr: "Zipper la sélection", de: "Auswahl zippen", it: "Comprimi selezione", es: "Comprimir selección" },
  "fileexport.jobsHeading": { en: "Export jobs", fr: "Exports en cours", de: "Exportaufträge", it: "Esportazioni", es: "Exportaciones" },
  "fileexport.noJobs": { en: "No export yet", fr: "Aucun export pour l'instant", de: "Noch kein Export", it: "Nessuna esportazione per ora", es: "Aún no hay ninguna exportación" },
  "fileexport.jobRunning": { en: "Zipping…", fr: "Compression en cours…", de: "Wird gezippt…", it: "Compressione in corso…", es: "Comprimiendo…" },
  "fileexport.jobDownload": { en: "Download", fr: "Télécharger", de: "Herunterladen", it: "Scarica", es: "Descargar" },
  "fileexport.jobError": { en: "Failed", fr: "Échoué", de: "Fehlgeschlagen", it: "Non riuscito", es: "Fallido" },
};

/** Looks up `key` in the current language, falling back to English, then
 * to the bare key itself (visibly wrong, but never throws — a missing
 * translation should degrade, not crash a panel). `vars`, if given,
 * substitutes `{token}` placeholders (e.g. t("views.unloadConfirm",
 * {name: "guider1"})) - the one bit of interpolation this deliberately
 * small module supports, needed for the handful of local sentences built
 * around a dynamic value (a module name, a count...). */
export function t(key, vars) {
  const entry = STRINGS[key];
  let str;
  if (!entry) {
    console.warn(`[i18n] missing key "${key}"`);
    str = key;
  } else {
    str = entry[currentLang] || entry[DEFAULT_LANG] || key;
  }
  if (vars) str = str.replace(/\{(\w+)\}/g, (m, k) => (k in vars ? vars[k] : m));
  return str;
}
