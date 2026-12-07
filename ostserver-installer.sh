#!/bin/bash
#
# Interactive install/update wizard for ostserver - "here's what we
# found, here's what we can do, what do you want". Replaces the 3
# separate per-distro scripts (install-latest-complete{,-arch,-fedora}.sh,
# now kept only as -deprecated.sh pointers) with a single menu-driven
# entry point: detects the distro/arch, offers only the package
# sources that actually exist for it, lets the user pick how much to
# install, then remembers that choice in /etc/ost/ost-install.conf so a
# second run becomes an update instead of asking everything again.
#
# Not meant to be downloaded/kept by users directly - ostserver.sh
# fetches this file fresh from main on every run, so whatever lands here
# is live the moment it's on main.
#
# Supported systems only (anything else exits with a clear message):
#   - Ubuntu 26.04 amd64          -> our GitLab packages OR the Launchpad PPA
#   - Ubuntu 26.04 arm64 (Pi)     -> Launchpad PPA only (no arm64 .deb published)
#   - Fedora amd64                -> our GitLab packages only
#   - Arch amd64                  -> our GitLab packages only
#
# Package channels (never "nightly" - that one is CI-only, a dev build
# from an arbitrary branch must never be offered to an end user):
#   - GitLab source:    "latest" (rolling) or a specific released
#                        version, listed from the project's own tags
#   - Launchpad source: "ostserver" (stable, ppa:gehelem/ostserver) or
#                        "ostserver-daily" (ppa:gehelem/ostserver-daily)
set -e

# ---------------------------------------------------------------------
# i18n - EN/FR/DE/ES/IT, detected from the environment at launch,
# falling back to EN for anything else or any key missing a
# translation. Every MSG_* table below is authored in English first;
# the other four languages are added as further [xx]=... entries in
# the same declare -A blocks, not separate files - this is a single
# self-contained script, not a project with its own i18n pipeline.
# ---------------------------------------------------------------------
detect_locale()
{
    local raw="${LC_ALL:-${LC_MESSAGES:-${LANG:-en}}}"
    case "${raw%%_*}" in
        fr|de|es|it) LOCALE="${raw%%_*}" ;;
        *)           LOCALE="en" ;;
    esac
}

# t <key> [NAME=value ...] - looks up MSG_<key>[LOCALE], falling back to
# MSG_<key>[en] if that language has no entry for this key yet. Message
# text uses {name} placeholders instead of ${name} on purpose - every
# language has apostrophes (don't/c'est/l'installation...), which are
# fine unescaped in a double-quoted bash string but not in a
# single-quoted one, and {name} has no meaning to bash itself inside
# either, so a translated string can be pasted in as plain text without
# worrying about accidentally triggering real variable expansion.
t()
{
    local key="$1"; shift
    local arr="MSG_${key}"
    local -n ref="${arr}"
    local text="${ref[${LOCALE}]:-${ref[en]}}"
    local pair name value
    for pair in "$@"; do
        name="${pair%%=*}"
        value="${pair#*=}"
        text="${text//\{${name}\}/${value}}"
    done
    printf '%s' "${text}"
}

GITLAB_API="https://gitlab.ostserver.fr/api/v4/projects/1"
GENERIC_REGISTRY="${GITLAB_API}/packages/generic"
GITLAB_RAW="https://gitlab.ostserver.fr/ost/ostserver/-/raw/main"
STATE_DIR="/etc/ost"
STATE_FILE="${STATE_DIR}/ost-install.conf"

# Passed through to the package postinst so it configures the service
# for the real user, not "root" - see cmake/cpack/postinst's own
# comment on why $SUDO_USER alone is not reliable here.
export OST_INSTALL_USER="$(id -un)"

# ---------------------------------------------------------------------
# User-facing strings - EN authored here, FR/DE/ES/IT added as further
# [xx]=... entries in each block below (not separate files, see t()
# above). Covers every prompt and every progress/status line - not code
# comments, which stay English-only project-wide.
# ---------------------------------------------------------------------
declare -A MSG_unsupported_os=(
    [en]="This installer only supports Ubuntu 26.04 (amd64/arm64, arm64 is Raspberry Pi), Fedora (amd64) and Arch (amd64)."
    [fr]="Cet installeur ne prend en charge que Ubuntu 26.04 (amd64/arm64, arm64 = Raspberry Pi), Fedora (amd64) et Arch (amd64)."
    [de]="Dieser Installer unterstützt nur Ubuntu 26.04 (amd64/arm64, arm64 ist Raspberry Pi), Fedora (amd64) und Arch (amd64)."
    [es]="Este instalador solo admite Ubuntu 26.04 (amd64/arm64, arm64 es Raspberry Pi), Fedora (amd64) y Arch (amd64)."
    [it]="Questo programma di installazione supporta solo Ubuntu 26.04 (amd64/arm64, arm64 è Raspberry Pi), Fedora (amd64) e Arch (amd64)."
)
declare -A MSG_legacy_2404_install=(
    [en]="Ubuntu 24.04 is no longer supported by this installer (StellarSolver's Qt6 system package is only published for 26.04). Your existing ostserver install keeps working as-is - to get new releases, upgrade the machine to Ubuntu 26.04 first, then re-run this script."
    [fr]="Ubuntu 24.04 n'est plus pris en charge par cet installeur (le paquet système Qt6 de StellarSolver n'est publié que pour 26.04). Votre installation ostserver existante continue de fonctionner telle quelle - pour recevoir les nouvelles versions, passez d'abord la machine en Ubuntu 26.04, puis relancez ce script."
    [de]="Ubuntu 24.04 wird von diesem Installer nicht mehr unterstützt (das Qt6-Systempaket von StellarSolver wird nur für 26.04 veröffentlicht). Ihre bestehende ostserver-Installation funktioniert unverändert weiter - um neue Versionen zu erhalten, aktualisieren Sie die Maschine zuerst auf Ubuntu 26.04 und führen Sie dieses Skript dann erneut aus."
    [es]="Ubuntu 24.04 ya no es compatible con este instalador (el paquete del sistema Qt6 de StellarSolver solo se publica para 26.04). Su instalación de ostserver existente sigue funcionando sin cambios - para recibir nuevas versiones, actualice primero la máquina a Ubuntu 26.04 y luego vuelva a ejecutar este script."
    [it]="Ubuntu 24.04 non è più supportato da questo programma di installazione (il pacchetto di sistema Qt6 di StellarSolver è pubblicato solo per la 26.04). L'installazione ostserver esistente continua a funzionare senza modifiche - per ricevere le nuove versioni, aggiorna prima la macchina a Ubuntu 26.04, poi esegui di nuovo questo script."
)
declare -A MSG_unsupported_detected=(
    [en]="Detected: {os} {ver} ({arch})."
    [fr]="Détecté : {os} {ver} ({arch})."
    [de]="Erkannt: {os} {ver} ({arch})."
    [es]="Detectado: {os} {ver} ({arch})."
    [it]="Rilevato: {os} {ver} ({arch})."
)
declare -A MSG_preflight_ostserver_warning=(
    [en]="- ostserver (or ostserver-complete) is already installed on this machine, outside of this script (no previous run recorded here). Continuing will reinstall/upgrade it - your existing ~/.ost/ostserver.parms is not touched by that.\n\n"
    [fr]="- ostserver (ou ostserver-complete) est déjà installé sur cette machine, en dehors de ce script (aucune exécution précédente enregistrée ici). Continuer va le réinstaller/mettre à jour - votre fichier ~/.ost/ostserver.parms existant n'est pas touché par cette opération.\n\n"
    [de]="- ostserver (oder ostserver-complete) ist auf dieser Maschine bereits installiert, außerhalb dieses Skripts (hier ist kein vorheriger Lauf verzeichnet). Wenn Sie fortfahren, wird es neu installiert/aktualisiert - Ihre bestehende Datei ~/.ost/ostserver.parms wird davon nicht berührt.\n\n"
    [es]="- ostserver (u ostserver-complete) ya está instalado en esta máquina, fuera de este script (no hay ninguna ejecución previa registrada aquí). Si continúa, se reinstalará/actualizará - su archivo ~/.ost/ostserver.parms existente no se ve afectado por esto.\n\n"
    [it]="- ostserver (o ostserver-complete) è già installato su questa macchina, indipendentemente da questo script (qui non è registrata nessuna esecuzione precedente). Continuando verrà reinstallato/aggiornato - il file ~/.ost/ostserver.parms esistente non viene toccato da questa operazione.\n\n"
)
declare -A MSG_preflight_nginx_warning=(
    [en]="- nginx is already installed. The \"complete\" profile adds its own site alongside whatever nginx already serves - check for a conflict (default_server, same port) before confirming that profile.\n\n"
    [fr]="- nginx est déjà installé. Le profil \"complete\" ajoute son propre site à côté de ce que nginx sert déjà - vérifiez l'absence de conflit (default_server, même port) avant de confirmer ce profil.\n\n"
    [de]="- nginx ist bereits installiert. Das Profil \"complete\" fügt seine eigene Site neben allem hinzu, was nginx bereits ausliefert - prüfen Sie auf einen Konflikt (default_server, gleicher Port), bevor Sie dieses Profil bestätigen.\n\n"
    [es]="- nginx ya está instalado. El perfil \"complete\" añade su propio sitio junto a lo que nginx ya esté sirviendo - compruebe que no haya conflicto (default_server, mismo puerto) antes de confirmar ese perfil.\n\n"
    [it]="- nginx è già installato. Il profilo \"complete\" aggiunge il proprio sito accanto a quanto nginx già serve - verificare l'assenza di conflitti (default_server, stessa porta) prima di confermare questo profilo.\n\n"
)
declare -A MSG_preflight_port80_warning=(
    [en]="- something is already listening on port 80. nginx (if this install adds it) may fail to start until that's freed.\n\n"
    [fr]="- quelque chose écoute déjà sur le port 80. nginx (si cette installation l'ajoute) risque de ne pas démarrer tant que ce port n'est pas libéré.\n\n"
    [de]="- auf Port 80 hört bereits etwas anderes. nginx (falls diese Installation es hinzufügt) startet dann möglicherweise erst, wenn dieser Port wieder frei ist.\n\n"
    [es]="- algo ya está escuchando en el puerto 80. nginx (si esta instalación lo añade) puede no arrancar hasta que ese puerto quede libre.\n\n"
    [it]="- qualcosa è già in ascolto sulla porta 80. nginx (se questa installazione lo aggiunge) potrebbe non avviarsi finché quella porta non viene liberata.\n\n"
)
declare -A MSG_preflight_header=(
    [en]="Before we start, a couple of things worth knowing about this machine:\n\n{warnings}Nothing has been changed yet - this is only a heads-up."
    [fr]="Avant de commencer, voici quelques points à connaître sur cette machine :\n\n{warnings}Rien n'a encore été modifié - ceci n'est qu'un avertissement."
    [de]="Bevor wir beginnen, ein paar Dinge, die Sie über diese Maschine wissen sollten:\n\n{warnings}Es wurde noch nichts geändert - dies ist nur ein Hinweis."
    [es]="Antes de empezar, conviene saber un par de cosas sobre esta máquina:\n\n{warnings}Todavía no se ha cambiado nada - esto es solo un aviso."
    [it]="Prima di iniziare, un paio di cose utili da sapere su questa macchina:\n\n{warnings}Non è stato ancora modificato nulla - questo è solo un avviso."
)
declare -A MSG_source_prompt=(
    [en]="Where should the ostserver package come from?"
    [fr]="D'où le paquet ostserver doit-il venir ?"
    [de]="Woher soll das ostserver-Paket kommen?"
    [es]="¿De dónde debe venir el paquete ostserver?"
    [it]="Da dove deve arrivare il pacchetto ostserver?"
)
declare -A MSG_source_gitlab_desc=(
    [en]="GitLab registry (our own .deb, manual updates via this script)"
    [fr]="Registre GitLab (notre propre .deb, mises à jour manuelles via ce script)"
    [de]="GitLab-Registry (unser eigenes .deb-Paket, manuelle Updates über dieses Skript)"
    [es]="Registro de GitLab (nuestro propio .deb, actualizaciones manuales mediante este script)"
    [it]="Registry GitLab (il nostro .deb, aggiornamenti manuali tramite questo script)"
)
declare -A MSG_source_ppa_desc=(
    [en]="Launchpad PPA (apt-managed, auto-updates with apt upgrade)"
    [fr]="PPA Launchpad (géré par apt, mis à jour automatiquement avec apt upgrade)"
    [de]="Launchpad-PPA (von apt verwaltet, aktualisiert sich automatisch mit apt upgrade)"
    [es]="PPA de Launchpad (gestionado por apt, se actualiza automáticamente con apt upgrade)"
    [it]="PPA Launchpad (gestito da apt, si aggiorna automaticamente con apt upgrade)"
)
declare -A MSG_version_prompt=(
    [en]="Which version?"
    [fr]="Quelle version ?"
    [de]="Welche Version?"
    [es]="¿Qué versión?"
    [it]="Quale versione?"
)
declare -A MSG_version_latest_desc=(
    [en]="Latest (rolling release, recommended)"
    [fr]="Dernière version (rolling release, recommandé)"
    [de]="Neueste (Rolling Release, empfohlen)"
    [es]="Última (rolling release, recomendado)"
    [it]="Ultima (rolling release, consigliata)"
)
declare -A MSG_version_pick_desc=(
    [en]="Pick a specific released version"
    [fr]="Choisir une version publiée spécifique"
    [de]="Eine bestimmte veröffentlichte Version wählen"
    [es]="Elegir una versión publicada específica"
    [it]="Scegliere una versione pubblicata specifica"
)
declare -A MSG_tags_unreachable=(
    [en]="Could not reach the GitLab tag list - falling back to latest."
    [fr]="Impossible d'atteindre la liste des tags GitLab - retour à la dernière version."
    [de]="Die GitLab-Tag-Liste war nicht erreichbar - es wird auf 'latest' zurückgegriffen."
    [es]="No se pudo acceder a la lista de tags de GitLab - se usará 'latest'."
    [it]="Impossibile raggiungere l'elenco dei tag GitLab - si procede con 'latest'."
)
declare -A MSG_pick_version_prompt=(
    [en]="Pick a version:"
    [fr]="Choisissez une version :"
    [de]="Wählen Sie eine Version:"
    [es]="Elija una versión:"
    [it]="Scegliere una versione:"
)
declare -A MSG_version_item_desc=(
    [en]="version {tag}"
    [fr]="version {tag}"
    [de]="Version {tag}"
    [es]="versión {tag}"
    [it]="versione {tag}"
)
declare -A MSG_channel_prompt=(
    [en]="Which Launchpad channel?"
    [fr]="Quel canal Launchpad ?"
    [de]="Welcher Launchpad-Kanal?"
    [es]="¿Qué canal de Launchpad?"
    [it]="Quale canale Launchpad?"
)
declare -A MSG_channel_stable_desc=(
    [en]="Stable (ppa:gehelem/ostserver)"
    [fr]="Stable (ppa:gehelem/ostserver)"
    [de]="Stabil (ppa:gehelem/ostserver)"
    [es]="Estable (ppa:gehelem/ostserver)"
    [it]="Stabile (ppa:gehelem/ostserver)"
)
declare -A MSG_channel_daily_desc=(
    [en]="Daily builds (ppa:gehelem/ostserver-daily)"
    [fr]="Builds quotidiens (ppa:gehelem/ostserver-daily)"
    [de]="Tägliche Builds (ppa:gehelem/ostserver-daily)"
    [es]="Builds diarios (ppa:gehelem/ostserver-daily)"
    [it]="Build giornalieri (ppa:gehelem/ostserver-daily)"
)
declare -A MSG_profile_prompt=(
    [en]="What do you want to install?"
    [fr]="Que voulez-vous installer ?"
    [de]="Was möchten Sie installieren?"
    [es]="¿Qué desea instalar?"
    [it]="Cosa si desidera installare?"
)
declare -A MSG_profile_complete_desc=(
    [en]="Complete: backend + web UI, service, docs, INDI drivers, astrometry indexes"
    [fr]="Complet : back-end + interface web, service, documentation, drivers INDI, index astrometry"
    [de]="Komplett: Backend + Web-UI, Dienst, Dokumentation, INDI-Treiber, Astrometry-Indizes"
    [es]="Completo: back-end + interfaz web, servicio, documentación, drivers INDI, índices de astrometry"
    [it]="Completo: back-end + interfaccia web, servizio, documentazione, driver INDI, indici astrometry"
)
declare -A MSG_profile_minimal_desc=(
    [en]="Minimal: backend only (you already have a frontend/INDI/astrometry set up)"
    [fr]="Minimal : back-end seul (vous avez déjà un frontend/INDI/astrometry configuré)"
    [de]="Minimal: nur Backend (Sie haben bereits ein Frontend/INDI/astrometry eingerichtet)"
    [es]="Minimal: solo el back-end (ya tiene un frontend/INDI/astrometry configurado)"
    [it]="Minimal: solo back-end (si ha già un frontend/INDI/astrometry configurato)"
)
declare -A MSG_profile_custom_desc=(
    [en]="Custom: pick components individually"
    [fr]="Personnalisé : choisir les composants individuellement"
    [de]="Benutzerdefiniert: Komponenten einzeln auswählen"
    [es]="Personalizado: elegir los componentes individualmente"
    [it]="Personalizzato: scegliere i componenti singolarmente"
)
declare -A MSG_components_prompt=(
    [en]="Choose what to install:"
    [fr]="Choisissez ce qu'il faut installer :"
    [de]="Wählen Sie, was installiert werden soll:"
    [es]="Elija qué instalar:"
    [it]="Scegliere cosa installare:"
)
declare -A MSG_comp_webui_desc=(
    [en]="Web UI + nginx (installs ostserver-complete instead of ostserver)"
    [fr]="Interface web + nginx (installe ostserver-complete au lieu de ostserver)"
    [de]="Web-UI + nginx (installiert ostserver-complete statt ostserver)"
    [es]="Interfaz web + nginx (instala ostserver-complete en lugar de ostserver)"
    [it]="Interfaccia web + nginx (installa ostserver-complete invece di ostserver)"
)
declare -A MSG_comp_indidrivers_desc=(
    [en]="INDI 3rd-party drivers (most cameras/mounts need these)"
    [fr]="Drivers INDI tiers (la plupart des caméras/montures en ont besoin)"
    [de]="INDI-Treiber von Drittanbietern (die meisten Kameras/Montierungen benötigen diese)"
    [es]="Drivers INDI de terceros (la mayoría de las cámaras/monturas los necesitan)"
    [it]="Driver INDI di terze parti (necessari alla maggior parte delle camere/montature)"
)
declare -A MSG_comp_astrometry_desc=(
    [en]="Astrometry.net + base plate-solving indexes (~150 MB)"
    [fr]="Astrometry.net + index de base pour le plate solving (~150 Mo)"
    [de]="Astrometry.net + Basis-Indizes für das Plate Solving (~150 MB)"
    [es]="Astrometry.net + índices base para el plate solving (~150 MB)"
    [it]="Astrometry.net + indici di base per il plate solving (~150 MB)"
)
declare -A MSG_comp_documentation_desc=(
    [en]="Documentation site (Hugo, served under /documentation/)"
    [fr]="Site de documentation (Hugo, servi sous /documentation/)"
    [de]="Dokumentationsseite (Hugo, ausgeliefert unter /documentation/)"
    [es]="Sitio de documentación (Hugo, servido bajo /documentation/)"
    [it]="Sito di documentazione (Hugo, servito sotto /documentation/)"
)
declare -A MSG_comp_gsc_desc=(
    [en]="gsc (feeds INDI's CCD/Guide simulator - optional)"
    [fr]="gsc (alimente le simulateur CCD/Guide d'INDI - optionnel)"
    [de]="gsc (versorgt den CCD/Guide-Simulator von INDI mit Daten - optional)"
    [es]="gsc (alimenta el simulador CCD/Guide de INDI - opcional)"
    [it]="gsc (alimenta il simulatore CCD/Guide di INDI - opzionale)"
)
declare -A MSG_downloading_x=(
    [en]="Downloading {name}..."
    [fr]="Téléchargement de {name}..."
    [de]="Lade {name} herunter..."
    [es]="Descargando {name}..."
    [it]="Download di {name} in corso..."
)
declare -A MSG_download_error=(
    [en]="ERROR: {file} was not published for version '{channel}' - pick 'latest' or a more recent version."
    [fr]="ERREUR : {file} n'a pas été publié pour la version '{channel}' - choisissez 'latest' ou une version plus récente."
    [de]="FEHLER: {file} wurde für Version '{channel}' nicht veröffentlicht - wählen Sie 'latest' oder eine neuere Version."
    [es]="ERROR: {file} no se publicó para la versión '{channel}' - elija 'latest' o una versión más reciente."
    [it]="ERRORE: {file} non è stato pubblicato per la versione '{channel}' - scegliere 'latest' o una versione più recente."
)
declare -A MSG_installing_indi_drivers=(
    [en]="Installing INDI 3rd-party drivers..."
    [fr]="Installation des drivers INDI tiers..."
    [de]="INDI-Treiber von Drittanbietern werden installiert..."
    [es]="Instalando drivers INDI de terceros..."
    [it]="Installazione dei driver INDI di terze parti in corso..."
)
declare -A MSG_fixing_qhy_fxload=(
    [en]="Replacing fxload with an FX3-capable build (needed for QHY's USB3 cameras)..."
    [fr]="Remplacement de fxload par une version gérant le FX3 (nécessaire pour les caméras USB3 de QHY)..."
    [de]="fxload wird durch eine FX3-fähige Version ersetzt (für QHYs USB3-Kameras erforderlich)..."
    [es]="Sustituyendo fxload por una versión compatible con FX3 (necesaria para las cámaras USB3 de QHY)..."
    [it]="Sostituzione di fxload con una versione compatibile FX3 (necessaria per le camere USB3 di QHY)..."
)
declare -A MSG_building_aur_pkg=(
    [en]="Building {pkg} from AUR (compiles real code, can take a while)..."
    [fr]="Compilation de {pkg} depuis AUR (compile du vrai code, peut prendre du temps)..."
    [de]="{pkg} wird aus dem AUR kompiliert (echter Code, kann eine Weile dauern)..."
    [es]="Compilando {pkg} desde AUR (compila código real, puede tardar un poco)..."
    [it]="Compilazione di {pkg} da AUR (compila codice reale, può richiedere un po' di tempo)..."
)
declare -A MSG_enabling_copr=(
    [en]="Enabling the {repo} COPR (community-maintained, not an official Fedora/RPM Fusion repo) and installing INDI 3rd-party drivers..."
    [fr]="Activation du dépôt COPR {repo} (maintenu par la communauté, pas un dépôt officiel Fedora/RPM Fusion) et installation des drivers INDI tiers..."
    [de]="Das COPR-Repository {repo} wird aktiviert (von der Community gepflegt, kein offizielles Fedora-/RPM-Fusion-Repository) und die INDI-Treiber von Drittanbietern werden installiert..."
    [es]="Activando el repositorio COPR {repo} (mantenido por la comunidad, no un repositorio oficial de Fedora/RPM Fusion) e instalando los drivers INDI de terceros..."
    [it]="Abilitazione del repository COPR {repo} (mantenuto dalla community, non un repository ufficiale Fedora/RPM Fusion) e installazione dei driver INDI di terze parti..."
)
declare -A MSG_jack2_conflict_question=(
    [en]="The INDI 3rd-party drivers build needs pipewire-jack, which conflicts with jack2 (already installed on this machine - pacman can't have both at once). Remove jack2 so pipewire-jack can be installed? (ostserver itself has no use for either package.)"
    [fr]="La compilation des drivers INDI tiers a besoin de pipewire-jack, qui est en conflit avec jack2 (déjà installé sur cette machine - pacman ne peut pas garder les deux). Supprimer jack2 pour pouvoir installer pipewire-jack ? (ostserver n'a lui-même besoin d'aucun des deux.)"
    [de]="Der Build der INDI-Treiber von Drittanbietern benötigt pipewire-jack, das mit jack2 in Konflikt steht (auf dieser Maschine bereits installiert - pacman kann nicht beide gleichzeitig behalten). jack2 entfernen, damit pipewire-jack installiert werden kann? (ostserver selbst benötigt keines von beiden.)"
    [es]="La compilación de los drivers INDI de terceros necesita pipewire-jack, que entra en conflicto con jack2 (ya instalado en esta máquina - pacman no puede mantener ambos a la vez). ¿Eliminar jack2 para poder instalar pipewire-jack? (ostserver no necesita ninguno de los dos.)"
    [it]="La compilazione dei driver INDI di terze parti richiede pipewire-jack, che è in conflitto con jack2 (già installato su questa macchina - pacman non può mantenere entrambi). Rimuovere jack2 per poter installare pipewire-jack? (ostserver di per sé non ha bisogno di nessuno dei due.)"
)
declare -A MSG_jack2_conflict_skipped=(
    [en]="Skipping the INDI 3rd-party drivers for now, since jack2 is in the way. Remove it yourself and run this installer again to install them later."
    [fr]="Les drivers INDI tiers sont ignorés pour l'instant, jack2 étant dans le passage. Supprimez-le vous-même puis relancez cet installeur pour les installer plus tard."
    [de]="Die INDI-Treiber von Drittanbietern werden vorerst übersprungen, da jack2 im Weg ist. Entfernen Sie es selbst und starten Sie diesen Installer erneut, um sie später zu installieren."
    [es]="Se omiten por ahora los drivers INDI de terceros, ya que jack2 lo impide. Elimínelo usted mismo y vuelva a ejecutar este instalador para instalarlos más adelante."
    [it]="I driver INDI di terze parti vengono saltati per ora, poiché jack2 è di intralcio. Rimuovetelo voi stessi e rieseguite questo programma di installazione per installarli in seguito."
)
declare -A MSG_installing_astrometry_base=(
    [en]="Installing astrometry.net + base plate-solving indexes (wide field >5°, ~152 MB)..."
    [fr]="Installation d'astrometry.net + index de base pour le plate solving (champ large >5°, ~152 Mo)..."
    [de]="astrometry.net + Basis-Indizes für das Plate Solving werden installiert (Weitfeld >5°, ~152 MB)..."
    [es]="Instalando astrometry.net + índices base para el plate solving (campo amplio >5°, ~152 MB)..."
    [it]="Installazione di astrometry.net + indici di base per il plate solving in corso (campo largo >5°, ~152 MB)..."
)
declare -A MSG_narrowfield_prompt=(
    [en]="Additional astrometry.net indexes (long focal length / small sensor).\nNothing pre-selected - these can be several GB each."
    [fr]="Index astrometry.net supplémentaires (longue focale / petit capteur).\nRien n'est présélectionné - chacun peut peser plusieurs Go."
    [de]="Zusätzliche astrometry.net-Indizes (lange Brennweite / kleiner Sensor).\nStandardmäßig ist nichts ausgewählt - jeder kann mehrere GB groß sein."
    [es]="Índices adicionales de astrometry.net (distancia focal larga / sensor pequeño).\nNada preseleccionado - cada uno puede pesar varios GB."
    [it]="Indici astrometry.net aggiuntivi (focale lunga / sensore piccolo).\nNessuno preselezionato - ciascuno può pesare diversi GB."
)
declare -A MSG_no_index_selected=(
    [en]="No additional index selected."
    [fr]="Aucun index supplémentaire sélectionné."
    [de]="Kein zusätzlicher Index ausgewählt."
    [es]="No se seleccionó ningún índice adicional."
    [it]="Nessun indice aggiuntivo selezionato."
)
declare -A MSG_downloading_index=(
    [en]="Downloading index-{idx} (tiles 00-{last})..."
    [fr]="Téléchargement de index-{idx} (tuiles 00-{last})..."
    [de]="Lade index-{idx} herunter (Kacheln 00-{last})..."
    [es]="Descargando index-{idx} (tiles 00-{last})..."
    [it]="Download di index-{idx} in corso (tile 00-{last})..."
)
declare -A MSG_doc_not_published=(
    [en]="Documentation not published for '{channel}', skipping."
    [fr]="Documentation non publiée pour '{channel}', ignorée."
    [de]="Dokumentation für '{channel}' nicht veröffentlicht, wird übersprungen."
    [es]="Documentación no publicada para '{channel}', se omite."
    [it]="Documentazione non pubblicata per '{channel}', viene ignorata."
)
declare -A MSG_installing_gsc=(
    [en]="Installing gsc..."
    [fr]="Installation de gsc..."
    [de]="gsc wird installiert..."
    [es]="Instalando gsc..."
    [it]="Installazione di gsc in corso..."
)
declare -A MSG_enabling_ostserver=(
    [en]="Enabling and starting ostserver..."
    [fr]="Activation et démarrage d'ostserver..."
    [de]="ostserver wird aktiviert und gestartet..."
    [es]="Activando e iniciando ostserver..."
    [it]="Attivazione e avvio di ostserver in corso..."
)
declare -A MSG_wiring_nginx=(
    [en]="Wiring the real nginx config (the package only ships an example)..."
    [fr]="Mise en place de la configuration nginx réelle (le paquet ne fournit qu'un exemple)..."
    [de]="Die tatsächliche nginx-Konfiguration wird eingerichtet (das Paket liefert nur ein Beispiel)..."
    [es]="Configurando nginx de verdad (el paquete solo incluye un ejemplo)..."
    [it]="Configurazione della vera configurazione nginx in corso (il pacchetto fornisce solo un esempio)..."
)
declare -A MSG_opening_firewall_ports=(
    [en]="Opening the web UI (80) and WebSocket (9624) ports in firewalld..."
    [fr]="Ouverture des ports de l'interface web (80) et du WebSocket (9624) dans firewalld..."
    [de]="Die Ports für die Web-UI (80) und den WebSocket (9624) werden in firewalld geöffnet..."
    [es]="Abriendo en firewalld los puertos de la interfaz web (80) y del WebSocket (9624)..."
    [it]="Apertura delle porte dell'interfaccia web (80) e del WebSocket (9624) in firewalld in corso..."
)
declare -A MSG_done_label=(
    [en]="Done."
    [fr]="Terminé."
    [de]="Fertig."
    [es]="Hecho."
    [it]="Fatto."
)
declare -A MSG_web_ui_label=(
    [en]="Web UI: {url}"
    [fr]="Interface web : {url}"
    [de]="Web-UI: {url}"
    [es]="Interfaz web: {url}"
    [it]="Interfaccia web: {url}"
)
declare -A MSG_documentation_label=(
    [en]="Documentation: {url}"
    [fr]="Documentation : {url}"
    [de]="Dokumentation: {url}"
    [es]="Documentación: {url}"
    [it]="Documentazione: {url}"
)
declare -A MSG_fresh_install_detected=(
    [en]="Detected: {os} {ver} ({arch}).\n\nNo previous run of this script found on this machine - let's set one up."
    [fr]="Détecté : {os} {ver} ({arch}).\n\nAucune exécution précédente de ce script trouvée sur cette machine - configurons tout ça."
    [de]="Erkannt: {os} {ver} ({arch}).\n\nAuf dieser Maschine wurde kein vorheriger Lauf dieses Skripts gefunden - richten wir das jetzt ein."
    [es]="Detectado: {os} {ver} ({arch}).\n\nNo se encontró ninguna ejecución previa de este script en esta máquina - vamos a configurar una."
    [it]="Rilevato: {os} {ver} ({arch}).\n\nNessuna esecuzione precedente di questo script trovata su questa macchina - procediamo con la configurazione."
)
declare -A MSG_update_found=(
    [en]="Existing ostserver install found:\n\nSource: {source} ({channel})\nPackage: {package}\nComponents: {components}\n\nUpdating now."
    [fr]="Installation ostserver existante détectée :\n\nSource : {source} ({channel})\nPaquet : {package}\nComposants : {components}\n\nMise à jour en cours."
    [de]="Vorhandene ostserver-Installation gefunden:\n\nQuelle: {source} ({channel})\nPaket: {package}\nKomponenten: {components}\n\nWird jetzt aktualisiert."
    [es]="Se encontró una instalación de ostserver existente:\n\nOrigen: {source} ({channel})\nPaquete: {package}\nComponentes: {components}\n\nActualizando ahora."
    [it]="Trovata un'installazione di ostserver esistente:\n\nOrigine: {source} ({channel})\nPacchetto: {package}\nComponenti: {components}\n\nAggiornamento in corso."
)
declare -A MSG_install_summary_prompt=(
    [en]="Ready to install:\n\nSource: {source} ({channel})\nPackage: {package}\nComponents: {components}\n\nThis starts the real, long, unattended part - nothing has been installed yet."
    [fr]="Prêt à installer :\n\nSource : {source} ({channel})\nPaquet : {package}\nComposants : {components}\n\nCeci démarre la partie réelle, longue et non interactive - rien n'a encore été installé."
    [de]="Bereit zur Installation:\n\nQuelle: {source} ({channel})\nPaket: {package}\nKomponenten: {components}\n\nJetzt beginnt der eigentliche, lange, unbeaufsichtigte Teil - es wurde noch nichts installiert."
    [es]="Listo para instalar:\n\nOrigen: {source} ({channel})\nPaquete: {package}\nComponentes: {components}\n\nEsto da comienzo a la parte real, larga y desatendida - todavía no se ha instalado nada."
    [it]="Pronto per l'installazione:\n\nOrigine: {source} ({channel})\nPacchetto: {package}\nComponenti: {components}\n\nQuesto avvia la parte vera, lunga e non presidiata - non è stato ancora installato nulla."
)
declare -A MSG_add_more_indexes_question=(
    [en]="Add more astrometry.net indexes?"
    [fr]="Ajouter d'autres index astrometry.net ?"
    [de]="Weitere astrometry.net-Indizes hinzufügen?"
    [es]="¿Añadir más índices de astrometry.net?"
    [it]="Aggiungere altri indici astrometry.net?"
)
declare -A MSG_pinned_version_notice=(
    [en]="You're pinned to version {channel} - nothing to update there. Re-run with a fresh install if you want to switch versions."
    [fr]="Vous êtes figé sur la version {channel} - rien à mettre à jour de ce côté. Relancez une installation neuve si vous voulez changer de version."
    [de]="Sie sind auf Version {channel} festgelegt - dort gibt es nichts zu aktualisieren. Führen Sie eine Neuinstallation aus, wenn Sie die Version wechseln möchten."
    [es]="Está fijado a la versión {channel} - no hay nada que actualizar ahí. Vuelva a ejecutar con una instalación nueva si desea cambiar de versión."
    [it]="Si è fissati sulla versione {channel} - non c'è nulla da aggiornare in quel senso. Eseguire una nuova installazione se si desidera cambiare versione."
)
declare -A MSG_cancelled_label=(
    [en]="Cancelled."
    [fr]="Annulé."
    [de]="Abgebrochen."
    [es]="Cancelado."
    [it]="Annullato."
)

# ---------------------------------------------------------------------
# whiptail helpers - thin wrappers so the rest of the script reads as
# "ask this, get that" instead of repeating the 3>&1 1>&2 2>&3 dance
# everywhere. All of them exit the script if the user cancels/escapes
# (Cancel during setup has no sane partial state to fall back to).
# ---------------------------------------------------------------------
wt_msg() { whiptail --title "ostserver setup" --msgbox "$1" 20 78; }

wt_yesno() { whiptail --title "ostserver setup" --yesno "$1" 12 78; }

# wt_menu <prompt> <tag1> <item1> [<tag2> <item2> ...] -> prints chosen tag
wt_menu() {
    local prompt="$1"; shift
    whiptail --title "ostserver setup" --menu "$prompt" 20 78 10 "$@" 3>&1 1>&2 2>&3 \
        || { echo "$(t cancelled_label)" >&2; exit 1; }
}

# wt_checklist <prompt> <tag1> <item1> <ON|OFF> [...] -> prints chosen tags
wt_checklist() {
    local prompt="$1"; shift
    whiptail --title "ostserver setup" --checklist "$prompt" 20 78 10 "$@" 3>&1 1>&2 2>&3 \
        || { echo "$(t cancelled_label)" >&2; exit 1; }
}

# ---------------------------------------------------------------------
# Detection
# ---------------------------------------------------------------------
detect_os()
{
    . /etc/os-release
    OS_ID="${ID}"
    OS_VERSION_ID="${VERSION_ID}"

    case "$(uname -m)" in
        x86_64)  ARCH="amd64" ;;
        aarch64) ARCH="arm64" ;;
        *)       ARCH="$(uname -m)" ;;
    esac
}

# A pre-existing managed install (STATE_FILE present) on Ubuntu 24.04 gets
# a dedicated heads-up instead of the generic "unsupported" exit below -
# the install itself is untouched and keeps working, only this script's
# own update path is gone. A fresh install attempt on 24.04 (no state
# file) just falls through to check_supported_matrix's generic message.
check_legacy_2404()
{
    [ "${OS_ID}:${OS_VERSION_ID}" = "ubuntu:24.04" ] || return 0
    [ -f "${STATE_FILE}" ] || return 0
    echo "$(t legacy_2404_install)"
    exit 0
}

# Sets SUPPORT_LEVEL to one of: gitlab-only, ppa-or-gitlab, ppa-only, unsupported
check_supported_matrix()
{
    SUPPORT_LEVEL="unsupported"
    case "${OS_ID}:${OS_VERSION_ID}:${ARCH}" in
        ubuntu:26.04:amd64) SUPPORT_LEVEL="ppa-or-gitlab" ;;
        ubuntu:26.04:arm64) SUPPORT_LEVEL="ppa-only" ;;
        fedora:*:amd64)     SUPPORT_LEVEL="gitlab-only" ;;
        arch:*:amd64)       SUPPORT_LEVEL="gitlab-only" ;;
    esac

    if [ "${SUPPORT_LEVEL}" = "unsupported" ]; then
        echo "$(t unsupported_os)" >&2
        echo "$(t unsupported_detected os="${OS_ID}" ver="${OS_VERSION_ID}" arch="${ARCH}")" >&2
        exit 1
    fi
}

ensure_whiptail()
{
    command -v whiptail >/dev/null 2>&1 && return 0
    case "${OS_ID}" in
        ubuntu) sudo apt-get update -qq && sudo apt-get install -y whiptail ;;
        fedora) sudo dnf install -y newt ;;
        arch)   sudo pacman -S --needed --noconfirm libnewt ;;
    esac
}

# curl is needed up front for the GitLab tag listing (choose_source_and_
# channel, before install_prereqs ever runs) - not guaranteed present on
# a minimal cloud/server image, unlike wget which every distro here
# tends to ship by default.
ensure_curl()
{
    command -v curl >/dev/null 2>&1 && return 0
    case "${OS_ID}" in
        ubuntu) sudo apt-get update -qq && sudo apt-get install -y curl ;;
        fedora) sudo dnf install -y curl ;;
        arch)   sudo pacman -S --needed --noconfirm curl ;;
    esac
}

# ---------------------------------------------------------------------
# sudo keep-alive - some steps run a good while unattended (an Arch AUR
# build compiling real code, or a multi-GB astrometry index download on
# any distro), and sudo's own cached credential can expire partway
# through. Without this, pacman/makepkg/apt/dnf/wget's own internal
# sudo call can hit an expired credential and reprompt buried in the
# middle of that work - miss it and the whole step has to restart from
# scratch, not just resume. sudo -v up front, then refreshed every 20s
# in the background for the rest of the script's run, keeps every
# later sudo call - ours or a tool's own internal one, same tty, same
# session - already authenticated when it happens. 20s rather than a
# more relaxed interval: this machine's actual sudoers
# timestamp_timeout is unknown (not ours to inspect/change) - a
# shorter refresh costs nothing (sudo -n true is near-instant) and
# leaves far more margin against whatever that value turns out to be.
# ---------------------------------------------------------------------
SUDO_KEEPALIVE_PID=""
start_sudo_keepalive()
{
    sudo -v
    (
        # set -e (on for the whole script) reaches into this background
        # subshell too - without "|| true", the very first time sudo -n
        # true returns non-zero (the normal, expected outcome whenever
        # the ticket has lapsed a bit, not a real error) would kill this
        # loop for good, silently, long before the script itself exits,
        # leaving every later sudo call back to prompting.
        while kill -0 "$$" 2>/dev/null; do
            sudo -n true 2>/dev/null || true
            sleep 20 || true
        done
    ) &
    SUDO_KEEPALIVE_PID=$!
}

stop_sudo_keepalive()
{
    [ -n "${SUDO_KEEPALIVE_PID}" ] && kill "${SUDO_KEEPALIVE_PID}" 2>/dev/null
    true
}

# ---------------------------------------------------------------------
# Preflight: STATE_FILE missing only ever means "this script hasn't set
# anything up" - it says nothing about the machine itself. A manual
# install done before this script existed, or a machine already doing
# something else with nginx/port 80, is invisible to it otherwise.
# Warns, never blocks - nothing is touched here, the user decides how
# to proceed with what's actually asked next.
# ---------------------------------------------------------------------
is_ostserver_already_installed()
{
    case "${OS_ID}" in
        ubuntu) dpkg -s ostserver >/dev/null 2>&1 || dpkg -s ostserver-complete >/dev/null 2>&1 ;;
        fedora) rpm -q ostserver >/dev/null 2>&1 || rpm -q ostserver-complete >/dev/null 2>&1 ;;
        arch)   pacman -Qi ostserver >/dev/null 2>&1 || pacman -Qi ostserver-complete >/dev/null 2>&1 ;;
    esac
}

is_nginx_already_installed()
{
    case "${OS_ID}" in
        ubuntu) dpkg -s nginx >/dev/null 2>&1 ;;
        fedora) rpm -q nginx >/dev/null 2>&1 ;;
        arch)   pacman -Qi nginx >/dev/null 2>&1 ;;
    esac
}

is_port80_in_use()
{
    command -v ss >/dev/null 2>&1 && ss -ltn 2>/dev/null | grep -q ':80 '
}

preflight_checks()
{
    local warnings=""

    if is_ostserver_already_installed; then
        warnings="${warnings}$(t preflight_ostserver_warning)"
    fi

    if is_nginx_already_installed; then
        warnings="${warnings}$(t preflight_nginx_warning)"
    fi

    if is_port80_in_use; then
        warnings="${warnings}$(t preflight_port80_warning)"
    fi

    # set -e note: this function's own return status is whatever its
    # last statement leaves behind - without the explicit "true" below,
    # the no-warnings case (the common one) would make this function
    # itself return failure, and since it's called as a bare statement
    # in do_fresh_install(), that would silently kill the whole script
    # right after the very first dialog.
    if [ -n "${warnings}" ]; then
        wt_msg "$(t preflight_header warnings="${warnings}")"
    fi
    true
}

# ---------------------------------------------------------------------
# State file (drives update mode on a second run)
# ---------------------------------------------------------------------
save_state()
{
    sudo mkdir -p "${STATE_DIR}"
    cat <<EOF | sudo tee "${STATE_FILE}" >/dev/null
OS_ID=${OS_ID}
OS_VERSION_ID=${OS_VERSION_ID}
ARCH=${ARCH}
SOURCE=${SOURCE}
CHANNEL=${CHANNEL}
PACKAGE=${PACKAGE}
COMPONENTS="${COMPONENTS}"
EOF
}

load_state()
{
    # shellcheck disable=SC1090
    . "${STATE_FILE}"
}

has_component() { case " ${COMPONENTS} " in *" $1 "*) return 0 ;; *) return 1 ;; esac }

# ---------------------------------------------------------------------
# GitLab tag listing (anonymous, public project - no token needed, this
# script runs on a fresh end-user machine that has none). Capped at 15:
# plenty to pick a recent version from, never a wall of every release
# since day one.
# ---------------------------------------------------------------------
fetch_gitlab_tags()
{
    curl -fsS "${GITLAB_API}/repository/tags?per_page=15&order_by=updated&sort=desc" 2>/dev/null \
        | grep -o '"name":"[^"]*"' | sed 's/"name":"\(.*\)"/\1/'
}

# ---------------------------------------------------------------------
# Source + channel selection
# ---------------------------------------------------------------------
choose_source_and_channel()
{
    case "${SUPPORT_LEVEL}" in
        gitlab-only)
            SOURCE="gitlab"
            ;;
        ppa-only)
            SOURCE="ppa"
            ;;
        ppa-or-gitlab)
            SOURCE=$(wt_menu "$(t source_prompt)" \
                gitlab "$(t source_gitlab_desc)" \
                ppa    "$(t source_ppa_desc)")
            ;;
    esac

    if [ "${SOURCE}" = "gitlab" ]; then
        local choice
        choice=$(wt_menu "$(t version_prompt)" \
            latest "$(t version_latest_desc)" \
            pick   "$(t version_pick_desc)")
        if [ "${choice}" = "pick" ]; then
            local tags menu_args=()
            tags=$(fetch_gitlab_tags)
            if [ -z "${tags}" ]; then
                wt_msg "$(t tags_unreachable)"
                CHANNEL="latest"
            else
                while IFS= read -r tag; do
                    menu_args+=("$tag" "$(t version_item_desc tag="$tag")")
                done <<< "${tags}"
                CHANNEL=$(wt_menu "$(t pick_version_prompt)" "${menu_args[@]}")
            fi
        else
            CHANNEL="latest"
        fi
    else
        CHANNEL=$(wt_menu "$(t channel_prompt)" \
            ostserver       "$(t channel_stable_desc)" \
            ostserver-daily "$(t channel_daily_desc)")
    fi
}

# ---------------------------------------------------------------------
# Profile / components selection
# ---------------------------------------------------------------------
choose_profile()
{
    local profile
    profile=$(wt_menu "$(t profile_prompt)" \
        complete "$(t profile_complete_desc)" \
        minimal  "$(t profile_minimal_desc)" \
        custom   "$(t profile_custom_desc)")

    case "${profile}" in
        complete)
            PACKAGE="ostserver-complete"
            # indi-drivers left out of "complete" on Arch on purpose -
            # unlike Ubuntu/Fedora's prebuilt packages, it means
            # compiling a long list of AUR packages from source, much
            # slower and prone to packaging gaps. Still available
            # through "custom" below for whoever actually wants it.
            if [ "${OS_ID}" = "arch" ]; then
                COMPONENTS="astrometry documentation"
            else
                COMPONENTS="indi-drivers astrometry documentation"
            fi
            # if/then, not a bare "cond && action" - this is the last
            # statement of this branch, and set -e treats a function's
            # own last-executed command's exit status as the
            # function's own. On Ubuntu the condition here is always
            # false, so a bare "cond && action" form would make
            # choose_profile() itself look like it failed to whatever
            # bare-called it, with nothing actually wrong.
            if [ "${OS_ID}" != "ubuntu" ]; then
                COMPONENTS="${COMPONENTS} gsc"
            fi
            ;;
        minimal)
            PACKAGE="ostserver"
            COMPONENTS=""
            ;;
        custom)
            local indi_drivers_default="ON"
            [ "${OS_ID}" = "arch" ] && indi_drivers_default="OFF"
            local items=(
                webui    "$(t comp_webui_desc)" ON
                indi-drivers "$(t comp_indidrivers_desc)" "${indi_drivers_default}"
                astrometry   "$(t comp_astrometry_desc)" ON
                documentation "$(t comp_documentation_desc)" ON
            )
            if [ "${OS_ID}" != "ubuntu" ]; then
                items+=(gsc "$(t comp_gsc_desc)" OFF)
            fi
            COMPONENTS=$(wt_checklist "$(t components_prompt)" "${items[@]}")
            COMPONENTS="${COMPONENTS//\"/}"
            if has_component "webui"; then
                PACKAGE="ostserver-complete"
            else
                PACKAGE="ostserver"
            fi
            ;;
    esac
}

# ---------------------------------------------------------------------
# Package filename helpers - same naming convention as
# CI/CI-upload-release-*.sh and PACKAGE_REGISTRY_* in .gitlab-ci.yml.
# ---------------------------------------------------------------------
gitlab_suffix()
{
    case "${OS_ID}:${OS_VERSION_ID}" in
        ubuntu:26.04) echo "2604_amd64.deb" ;;
        fedora:*)     echo "fc_x86_64.rpm" ;;
        arch:*)       echo "arch_x86_64.pkg.tar.zst" ;;
    esac
}

download_gitlab_package()
{
    local pkg="$1" channel="$2"
    local file="${pkg}_${channel}_$(gitlab_suffix)"
    local url="${GENERIC_REGISTRY}/${channel}/${channel}/${file}"

    # Every call site captures this function's output via $(...) to get
    # the filename back - stdout has to carry that value and nothing
    # else. Our own status line goes to stderr for that reason (still
    # shows up live, just not captured) - but wget's own progress output
    # can't be trusted to stay off stdout too: wget2 (Fedora's default
    # wget provider since Fedora 38) writes "Downloading/Saving/HTTP
    # response" straight to stdout, not stderr the way classic wget1
    # does. -q silences it outright instead of guessing which stream it
    # prefers - our own line above already tells the user what's
    # happening.
    echo "$(t downloading_x name="${file}")" >&2
    if ! wget -q --output-document="${file}" "${url}"; then
        echo "$(t download_error file="${file}" channel="${channel}")" >&2
        exit 1
    fi
    echo "${file}"
}

install_package_file()
{
    local file="$1"
    case "${OS_ID}" in
        ubuntu) sudo apt update && sudo --preserve-env=OST_INSTALL_USER apt install -y "./${file}" ;;
        fedora) sudo dnf install -y "./${file}" ;;
        arch)   sudo pacman -U --noconfirm "./${file}" ;;
    esac
}

# ---------------------------------------------------------------------
# Per-distro prerequisites (INDI deps, universe/extra repos) - same
# packages the 3 original scripts installed, just not duplicated 3x.
# ---------------------------------------------------------------------
install_prereqs()
{
    # start_sudo_keepalive() belongs right here, not any earlier in
    # main() - nothing before this point (detecting the OS, the up-
    # front questions in do_fresh_install()/do_update()) ever runs long
    # enough to need it. Only what follows (apt/dnf/pacman, AUR builds,
    # astrometry downloads) does.
    start_sudo_keepalive
    trap stop_sudo_keepalive EXIT

    case "${OS_ID}" in
        ubuntu)
            sudo apt-get update -qq
            sudo apt-get install -y wget software-properties-common
            # libindi1 has never shipped in Ubuntu's own archives - this
            # PPA is the only source, on every Ubuntu path (GitLab .deb
            # or Launchpad alike). Its Launchpad build publishes
            # libindi1 for resolute/26.04 on both amd64 and arm64 - no
            # gap on the Pi.
            sudo add-apt-repository -y ppa:mutlaqja/ppa
            sudo add-apt-repository -y universe
            sudo apt update
            # ostserver's own Depends only ever covers libindi1 (it
            # links against it, so dpkg's shlibs:Depends picks it up
            # automatically) - indiserver itself is a separate process
            # this execs, never linked against, so nothing ever pulls
            # in indi-bin (the package that actually provides it)
            # automatically. Without this, --indiserver=Y has nothing
            # to start on a genuinely fresh machine.
            sudo apt-get install -y indi-bin
            ;;
        fedora)
            sudo dnf install -y wget >/dev/null 2>&1 || true
            # Same reasoning as indi-bin above, Fedora side: the RPM's
            # own auto-detected Requires doesn't reliably pull libindi
            # in - the old install-latest-complete-fedora.sh always
            # installed it alongside the package explicitly for the
            # same reason.
            sudo dnf install -y libindi >/dev/null 2>&1 || true
            ;;
        arch)
            sudo pacman -S --needed --noconfirm wget
            ;;
    esac
}

install_from_ppa()
{
    local ppa_name="$1" package="$2"
    sudo add-apt-repository -y "ppa:gehelem/${ppa_name}"
    sudo apt update
    sudo --preserve-env=OST_INSTALL_USER apt install -y "${package}"
}

# ---------------------------------------------------------------------
# Optional components - each one mirrors the exact logic already proven
# in install-latest-complete{,-arch,-fedora}.sh, just factored out so
# they can be called once instead of copy-pasted per distro.
# ---------------------------------------------------------------------
# Split choose/do like choose_narrowfield_indexes() above: the question
# (does the user want jack2 gone) is asked right before the long
# unattended install_indi_drivers() run, not buried in the middle of
# it - but NOT any earlier than that (see do_fresh_install()'s own
# comment on why). REMOVE_JACK2 carries the answer across; declining
# instead drops "indi-drivers" from COMPONENTS, since building it would
# just fail later without removing jack2 first.
REMOVE_JACK2=0
check_arch_jack2_conflict()
{
    [ "${OS_ID}" = "arch" ] || return 0
    has_component "indi-drivers" || return 0
    # pipewire-jack (pulled in by indi-3rdparty-libs' own dependencies)
    # and jack2 provide the same files - pacman refuses to have both
    # installed at once. --noconfirm alone can't answer that "remove
    # the conflicting package?" question (its own default is no), so
    # left unresolved this kills the whole AUR build further down.
    pacman -Qq jack2 >/dev/null 2>&1 || return 0

    if wt_yesno "$(t jack2_conflict_question)"; then
        REMOVE_JACK2=1
    else
        COMPONENTS="${COMPONENTS//indi-drivers/}"
        wt_msg "$(t jack2_conflict_skipped)"
    fi
}

# Ubuntu/Debian's own fxload package is a 2008-era build with no real
# FX3 support - QHY's USB3 camera generation (QHY5III, QHY600...) stays
# stuck in bootloader mode ("Cypress WestBridge" in lsusb) with it.
# indi-qhy's own udev rule (85-qhyccd.rules, shipped by
# indi-3rdparty-drivers) calls the hardcoded /sbin/fxload, so replacing
# that one binary is enough - no udev rule changes needed. Built from
# libusb's own examples/fxload.c (GPL-2.0-or-later), see fxload/README.md
# in this repo for the exact source commit and build flags. Arch already
# gets a working fxload from the AUR (its own build, same libusb source)
# as part of install_indi_drivers()'s own loop below - not affected.
install_qhy_fxload_fix()
{
    echo "$(t fixing_qhy_fxload)"
    local tmp
    tmp="$(mktemp)"
    wget -q --output-document="${tmp}" "${GITLAB_RAW}/fxload/fxload-${ARCH}"
    sudo install -o root -g root -m 755 "${tmp}" /usr/sbin/fxload
    rm -f "${tmp}"
}

install_indi_drivers()
{
    case "${OS_ID}" in
        ubuntu)
            echo "$(t installing_indi_drivers)"
            sudo apt install -y indi-3rdparty-libs indi-3rdparty-drivers
            install_qhy_fxload_fix
            ;;
        arch)
            # indi-3rdparty-drivers (AUR, maintainer astromatto) builds
            # straight from the official indilib/indi-3rdparty source
            # tarball, per its own PKGBUILD - same upstream as the
            # Debian/Fedora packages. It depends on a
            # second AUR-only package, indi-3rdparty-libs, which pacman
            # cannot resolve on its own (no AUR dependency resolution
            # without a helper) - build and install that one first.
            # Everything else in its own depends[] (dfu-util, fxload,
            # gpsd, libdc1394, limesuite, urjtag, zeromq) is in the
            # official repos, pacman -U pulls those in by itself -
            # except fxload, no longer in them at all (pacman can't
            # find a target for it) - still on the AUR though, same
            # maintainer as indi-3rdparty-libs/drivers themselves, so
            # built the same way, first in the loop below since
            # indi-3rdparty-drivers depends on it. And except libftdi
            # (needed by libqsi's own CMakeLists.txt, missing from that
            # depends[] entirely) - Arch's own package is "libftdi",
            # not "libftdi1", the Debian-style name cmake's own error
            # message suggests. indi-3rdparty-libs builds a wide spread
            # of optional drivers, each wanting its own library - other
            # gaps of the same kind may still turn up.
            # Plain "pacman -R jack2" breaks ffmpeg/portaudio, which
            # also depend on the "jack"/libjack.so=0-64 virtual
            # packages jack2 happens to provide - removing it alone,
            # outside of any transaction that also installs its
            # replacement, leaves those unresolved. Installing
            # pipewire-jack directly instead makes pacman replace jack2
            # for real, within the one transaction, so ffmpeg/portaudio
            # end up satisfied by pipewire-jack's own copy of the same
            # provides instead. --ask=4 (undocumented but stable, used
            # by Arch's own devtools for the same purpose) pre-answers
            # pacman's "remove the conflicting package?" question,
            # which plain --noconfirm never does (its own default
            # there is no).
            [ "${REMOVE_JACK2}" = "1" ] && sudo pacman -S --needed --noconfirm --ask=4 pipewire-jack
            sudo pacman -S --needed --noconfirm base-devel git libftdi
            local pkg dir
            for pkg in fxload indi-3rdparty-libs indi-3rdparty-drivers; do
                echo "$(t building_aur_pkg pkg="${pkg}")"
                # /var/tmp, not plain mktemp -d's own /tmp default -
                # /tmp is tmpfs (RAM-backed) on Arch by default, too
                # small on some machines for indi-3rdparty-libs' build
                # (bundles sizeable binary vendor SDKs - meade, nncam/
                # touptek...), which fails outright with "Disk quota
                # exceeded" otherwise. /var/tmp lives on the real disk
                # instead. TMPDIR exported too - moving makepkg's own
                # working directory isn't enough on its own, gcc/ld's
                # LTO still writes its own intermediate .o files
                # straight to /tmp (its own default, independent of
                # where the source/build tree lives), hitting the exact
                # same out-of-space failure one level down.
                dir=$(mktemp -d --tmpdir=/var/tmp)
                git clone "https://aur.archlinux.org/${pkg}.git" "${dir}"
                (cd "${dir}" && TMPDIR=/var/tmp makepkg -si --noconfirm)
                rm -rf "${dir}"
            done
            ;;
        fedora)
            # xsnrg/indi-3rdparty-bleeding (COPR) - same maintainer as
            # xsnrg/libindi and xsnrg/kstars (also used for Fedora
            # builds of this project's own dependencies elsewhere), one
            # RPM per driver (indi-asi, indi-qhy, indi-playerone...)
            # covering the same vendors targeted on every other distro.
            # Unlike libindi/kstars, this maintainer has no stable/
            # tagged counterpart for the 3rd-party drivers, only this
            # git-tracking "-bleeding" repo - closer in spirit to the
            # nightly channel this project otherwise refuses to offer
            # end users, but an acceptable tradeoff for a third-party
            # dependency, not OST's own build. 'indi-*' (quoted so dnf
            # expands it, not the shell)
            # installs every driver package in the repo rather than a
            # hardcoded list that would go stale as new ones are added.
            # --skip-broken: at least one of those packages
            # (indi-avalonud) has an unresolvable dependency (libzmq,
            # no provider in Fedora 44's own repos) - without it, that
            # one broken package blocks every other driver in the repo
            # from installing at all. Same "bleeding, variable quality"
            # tradeoff as the repo choice itself above.
            echo "$(t enabling_copr repo="xsnrg/indi-3rdparty-bleeding")"
            sudo dnf copr enable -y xsnrg/indi-3rdparty-bleeding
            sudo dnf install -y --skip-broken 'indi-*'
            ;;
    esac
}

install_astrometry_base()
{
    echo "$(t installing_astrometry_base)"
    case "${OS_ID}" in
        ubuntu) sudo apt install -y astrometry.net ;;
        fedora)
            # Fedora's astrometry RPM pulls in astrometry-data-4107-4119
            # (339 MB) as a dependency - a different, older index series
            # than the 4200-series this script fetches itself for every
            # distro alike, pure redundant weight.
            # --setopt=install_weak_deps=False should skip it if it's a
            # weak/Recommends dependency rather than a hard Requires -
            # not independently verified whether it actually does here.
            sudo dnf install -y --setopt=install_weak_deps=False astrometry
            ;;
        arch)
            sudo pacman -S --needed --noconfirm libnewt base-devel git
            # /var/tmp + TMPDIR, same reasoning as install_indi_drivers()'s
            # own AUR builds above - /tmp being tmpfs (RAM-backed) is an
            # Arch default, too small on some machines for a real build,
            # and gcc/ld's own LTO temp files need TMPDIR set too, not
            # just makepkg's own working directory moved.
            local dir; dir=$(mktemp -d --tmpdir=/var/tmp)
            git clone "https://aur.archlinux.org/astrometry.net.git" "${dir}"
            (cd "${dir}" && TMPDIR=/var/tmp makepkg -si --noconfirm)
            rm -rf "${dir}"
            ;;
    esac

    sudo mkdir -p /usr/share/astrometry
    for idx in 4208 4209 4210 4211 4212 4213 4214; do
        sudo wget -nc -q -P /usr/share/astrometry "http://data.astrometry.net/4200/index-${idx}.fits"
    done

    download_narrowfield_indexes
}

# Split in two on purpose (issue: a script that stops to ask a question
# every few minutes is painful to babysit) - choose_narrowfield_indexes()
# is the only part that talks to the user, called once up front
# alongside every other question; download_narrowfield_indexes() does
# the actual (possibly multi-GB, long-running) work later, silently,
# from SELECTED_INDEXES set by the choose step.
SELECTED_INDEXES=()
choose_narrowfield_indexes()
{
    local choices
    choices=$(whiptail --title "ostserver setup" \
        --checklist "$(t narrowfield_prompt)" \
        20 78 8 \
        "4207" "22'-30'    ~158 MB  (12 files)" OFF \
        "4206" "16'-22'    ~313 MB  (12 files)" OFF \
        "4205" "11'-16'    ~629 MB  (12 files)" OFF \
        "4204" " 8'-11'    ~1.2 GB  (48 files)" OFF \
        "4203" "5.6'-8'    ~2.5 GB  (48 files)" OFF \
        "4202" "4'-5.6'    ~4.7 GB  (48 files)" OFF \
        "4201" "2.8'-4'    ~8.6 GB  (48 files)" OFF \
        "4200" " 2'-2.8'   ~13.2 GB (48 files)" OFF \
        3>&1 1>&2 2>&3) || choices=""

    # Early return, not a bare "cond && action" at the end of the
    # function - an empty ${choices} (the common case - nothing
    # preselected here) is not an error, but it would still make
    # set -e treat this whole function as having failed, straight
    # through to this function's own caller - same class of bug as
    # choose_profile()'s own.
    [ -z "${choices}" ] && { SELECTED_INDEXES=(); return; }
    eval "SELECTED_INDEXES=(${choices})"
}

download_narrowfield_indexes()
{
    if [ "${#SELECTED_INDEXES[@]}" -eq 0 ]; then
        echo "$(t no_index_selected)"
        return
    fi
    for idx in "${SELECTED_INDEXES[@]}"; do
        local last
        case "${idx}" in
            4200|4201|4202|4203|4204) last=47 ;;
            *)                        last=11 ;;
        esac
        echo "$(t downloading_index idx="${idx}" last="${last}")"
        for i in $(seq -w 0 "${last}"); do
            sudo wget -nc -q -P /usr/share/astrometry "http://data.astrometry.net/4200/index-${idx}-${i}.fits"
        done
    done
}

install_documentation()
{
    local channel="$1"
    local doc_file="documentation_${channel}.tar.gz"
    local doc_url="${GENERIC_REGISTRY}/${channel}/${channel}/${doc_file}"
    local doc_dest="/var/www/pilost/documentation"

    echo "$(t downloading_x name="${doc_file}")"
    if wget --output-document="${doc_file}" "${doc_url}" 2>/dev/null; then
        sudo mkdir -p "${doc_dest}"
        sudo tar -xzf "${doc_file}" -C "${doc_dest}"
    else
        echo "$(t doc_not_published channel="${channel}")"
    fi
}

install_gsc()
{
    # No official Arch/Fedora package works under modern toolchains -
    # our own prebuilt one instead (same upstream source, issue #230
    # follow-up). Ubuntu gets it from the regular apt repos alongside
    # the other INDI packages, no special handling needed.
    local pkg suffix
    case "${OS_ID}" in
        fedora) pkg="gsc_fc_x86_64.rpm" ;;
        arch)   pkg="gsc_arch_x86_64.pkg.tar.zst" ;;
        *)      return ;;
    esac
    echo "$(t installing_gsc)"
    wget --output-document="${pkg}" "${GENERIC_REGISTRY}/gsc/1.2/${pkg}"
    case "${OS_ID}" in
        fedora) sudo dnf install -y "./${pkg}" ;;
        arch)   sudo pacman -U --noconfirm "./${pkg}" ;;
    esac
    sudo systemctl restart ostserver.service 2>/dev/null || true
}

# nginx wiring is only needed on Arch/Fedora - their packaging
# deliberately never enables the service or writes a live nginx config
# (both distros' own "hands-off" packaging convention), unlike the
# Debian/Ubuntu postinst which does this itself. Only relevant when the
# "webui" component (ostserver-complete) is actually installed.
wire_nginx_arch()
{
    echo "$(t enabling_ostserver)"
    sudo systemctl daemon-reload
    sudo systemctl enable --now ostserver.service

    echo "$(t wiring_nginx)"
    sudo pacman -S --needed --noconfirm nginx
    local conf=/etc/nginx/nginx.conf
    if ! grep -q 'include /etc/nginx/conf\.d/\*\.conf;' "${conf}" 2>/dev/null; then
        sudo sed -i '/^http {/a\    include /etc/nginx/conf.d/*.conf;' "${conf}"
    fi
    sudo mkdir -p /etc/nginx/conf.d
    sudo cp /usr/share/doc/ostserver-complete/pilost.conf.example /etc/nginx/conf.d/pilost.conf
    sudo systemctl enable --now nginx.service
    sudo systemctl reload nginx.service
}

wire_nginx_fedora()
{
    echo "$(t enabling_ostserver)"
    sudo systemctl daemon-reload
    sudo systemctl enable --now ostserver.service

    echo "$(t wiring_nginx)"
    sudo dnf install -y nginx
    # Fedora's stock nginx.conf has its own default "server_name _;"
    # block built directly into the main file - conf.d loads after it
    # and loses the "conflicting server name" fight otherwise. Brace-
    # counting awk: robust regardless of exact formatting, no-op if
    # already removed.
    sudo awk '
    /^[[:space:]]*server[[:space:]]*\{/ && !done {
        depth = 1; skip = 1; next
    }
    skip {
        if ($0 ~ /\{/) depth++
        if ($0 ~ /\}/) depth--
        if (depth == 0) { skip = 0; done = 1 }
        next
    }
    { print }
    ' /etc/nginx/nginx.conf > /tmp/nginx.conf.new
    sudo mv /tmp/nginx.conf.new /etc/nginx/nginx.conf
    sudo chown root:root /etc/nginx/nginx.conf
    sudo chmod 644 /etc/nginx/nginx.conf
    sudo restorecon -v /etc/nginx/nginx.conf

    sudo cp /usr/share/doc/ostserver-complete/pilost.conf.example /etc/nginx/conf.d/pilost.conf
    sudo restorecon -v /etc/nginx/conf.d/pilost.conf
    sudo systemctl enable --now nginx.service
    sudo systemctl reload nginx.service

    echo "$(t opening_firewall_ports)"
    sudo firewall-cmd --add-port=80/tcp --add-port=9624/tcp --permanent
    sudo firewall-cmd --reload
}

print_summary()
{
    local this_machine
    # hostname itself isn't guaranteed to exist - on Arch it's the
    # inetutils package, not part of base. A missing binary here would
    # otherwise crash the whole script under set -e, after ostserver/
    # nginx are already fully installed and running - a purely
    # cosmetic failure (just this closing message) would look like the
    # whole install had failed near the very end.
    this_machine="$(hostname -I 2>/dev/null | awk '{print $1}')" || true
    if [ -z "${this_machine}" ]; then
        this_machine="$(hostname 2>/dev/null)" || true
    fi
    this_machine="${this_machine:-localhost}"
    echo ""
    echo "$(t done_label)"
    echo "$(t web_ui_label url="http://${this_machine}/")"
    # Same set -e trap as preflight_checks() above: without the trailing
    # "true", a profile without the documentation component would make
    # this function - and whatever bare-called it last - return failure
    # and die silently right here.
    if has_component "documentation"; then
        echo "$(t documentation_label url="http://${this_machine}/documentation/")"
    fi
    true
}

# ---------------------------------------------------------------------
# Fresh install
# ---------------------------------------------------------------------
do_fresh_install()
{
    wt_msg "$(t fresh_install_detected os="${OS_ID}" ver="${OS_VERSION_ID}" arch="${ARCH}")"
    preflight_checks

    # Every question up front, nothing left to ask once the actual
    # (possibly long-running) install work starts below.
    choose_source_and_channel
    choose_profile
    has_component "astrometry" && choose_narrowfield_indexes

    # Plain msgbox on purpose, not another menu - a single <Ok>, no
    # list to navigate first, so none of the up-front menus/checklists'
    # own navigation quirks can apply here. Last chance to back out
    # (Ctrl-C) before any real, long, unattended work starts below.
    wt_msg "$(t install_summary_prompt source="${SOURCE}" channel="${CHANNEL}" package="${PACKAGE}" components="${COMPONENTS:-none}")"

    install_prereqs

    if [ "${SOURCE}" = "gitlab" ]; then
        local file
        file=$(download_gitlab_package "${PACKAGE}" "${CHANNEL}")
        install_package_file "${file}"
    else
        install_from_ppa "${CHANNEL}" "${PACKAGE}"
    fi

    # Not up front with the other questions above on purpose - jack2
    # isn't actually pre-existing on the machine, ostserver-complete's
    # own package install just above pulls it in transitively (ffmpeg/
    # portaudio depend on it). Checking any earlier, before that
    # install, always finds jack2 absent and skips straight past this,
    # leaving install_indi_drivers() below to hit the exact same
    # unresolved conflict it's meant to prevent. Still
    # asked before install_indi_drivers() itself, the one genuinely
    # long step left.
    check_arch_jack2_conflict
    has_component "indi-drivers" && install_indi_drivers
    has_component "astrometry"   && install_astrometry_base
    has_component "documentation" && install_documentation "${CHANNEL}"
    has_component "gsc"          && install_gsc

    if [ "${PACKAGE}" = "ostserver-complete" ] && [ "${OS_ID}" != "ubuntu" ]; then
        case "${OS_ID}" in
            arch)   wire_nginx_arch ;;
            fedora) wire_nginx_fedora ;;
        esac
    fi

    save_state
    print_summary
}

# ---------------------------------------------------------------------
# Update: stay on whatever was installed the first time around, just
# refresh the package (and optionally top up astrometry indexes) -
# never re-ask the profile/component questions.
# ---------------------------------------------------------------------
do_update()
{
    load_state
    wt_msg "$(t update_found source="${SOURCE}" channel="${CHANNEL}" package="${PACKAGE}" components="${COMPONENTS:-none}")"

    # Question up front, same reasoning as do_fresh_install(): nothing
    # left to ask once the actual update work starts below.
    local add_indexes="no"
    if wt_yesno "$(t add_more_indexes_question)"; then
        add_indexes="yes"
        choose_narrowfield_indexes
    fi

    install_prereqs

    if [ "${SOURCE}" = "gitlab" ]; then
        if [ "${CHANNEL}" = "latest" ]; then
            local file
            file=$(download_gitlab_package "${PACKAGE}" "${CHANNEL}")
            install_package_file "${file}"
        else
            wt_msg "$(t pinned_version_notice channel="${CHANNEL}")"
        fi
    else
        # apt upgrade covers it - the package is already tracking
        # whichever PPA channel was added at install time.
        sudo apt update && sudo apt upgrade -y "${PACKAGE}"
    fi

    [ "${add_indexes}" = "yes" ] && download_narrowfield_indexes

    print_summary
}

main()
{
    detect_locale
    detect_os
    check_legacy_2404
    check_supported_matrix
    ensure_whiptail
    ensure_curl

    if [ -f "${STATE_FILE}" ]; then
        do_update
    else
        do_fresh_install
    fi
}

main "$@"
