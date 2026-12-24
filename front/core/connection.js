// core/connection.js
//
// WebSocket connection lifecycle (connect/heartbeat/reconnection) plus a
// typed builder/sender for every documented client -> server command (see
// OST/documentation/content/dev/dev-client/client-messages.en.md). No DOM
// access, no rendering — this file only ever calls `this.ds.applyMessage()`
// on incoming frames and `this.socket.send()` on outgoing ones.

export class Connection {
  /** @param {import("./datastore.js").Datastore} datastore */
  constructor(datastore) {
    this.ds = datastore;
    this.socket = null;
    this.url = null;
    this.language = "en";
    this.heartbeatTimer = null;
    this.heartbeatIntervalMs = 30000; // per client-pattern.en.md's "Heartbeat" (optional, but sent regardless — see README)
    this._statusListeners = new Set();
    this._sendFailedListeners = new Set();
    this.status = "disconnected"; // "disconnected" | "connecting" | "connected"
    // Automatic reconnection (issue #256) - _manualClose tells the "close"
    // handler apart an intentional disconnect() from an unexpected drop;
    // true at construction since no connection attempt is in progress yet.
    this._manualClose = true;
    this._reconnectTimer = null;
    this._reconnectAttempts = 0;
    this._reconnectBaseMs = 2000;
    this._reconnectMaxMs = 30000;
  }

  onStatus(fn) {
    this._statusListeners.add(fn);
    fn(this.status);
    return () => this._statusListeners.delete(fn);
  }

  /** Fires whenever send() below drops a command on a closed socket (e.g.
   * the up-to-30s reconnect backoff window) - this file itself stays out
   * of the DOM (see the header comment), so it only notifies; showing
   * something about it is left to whoever calls this (app.js). */
  onSendFailed(fn) {
    this._sendFailedListeners.add(fn);
    return () => this._sendFailedListeners.delete(fn);
  }

  _setStatus(s) {
    this.status = s;
    for (const fn of this._statusListeners) { try { fn(s); } catch (e) { console.error(e); } }
  }

  /**
   * Opens the WebSocket, resets the datastore (client-pattern.en.md:
   * "On any disconnection, the client must entirely clear its datastore" —
   * applied here too so a manual reconnect never mixes stale + fresh
   * state), and sends `DU` once open. The server replies with a full `d`
   * dump (see datastore.js's reset()/applyMessage()).
   *
   * The public, fresh/user-initiated entry point - also used for the
   * very first connection. An automatic reconnect attempt (issue #256,
   * _scheduleReconnect() below) calls _openSocket() directly instead,
   * skipping the backoff-state reset below (_reconnectAttempts, the
   * _manualClose flip) - a retry must not look like a brand new
   * connection to that bookkeeping. The datastore itself needs no
   * special handling either way: the "close" that preceded this retry
   * already cleared it.
   */
  connect(url, opts) {
    this.url = url;
    this.language = (opts && opts.language) || this.language;
    this._manualClose = false;
    if (this._reconnectTimer) { clearTimeout(this._reconnectTimer); this._reconnectTimer = null; }
    this._reconnectAttempts = 0;
    this.ds.reset();
    this._openSocket();
  }

  /** The actual WebSocket creation, split out of connect() so an automatic
   * reconnect attempt can re-run just this part - reusing this.url/
   * this.language already stored, without connect()'s own backoff-state
   * reset (see _scheduleReconnect()'s own comment on why that matters). */
  _openSocket() {
    this._setStatus("connecting");
    const socket = new WebSocket(this.url);
    this.socket = socket;
    socket.addEventListener("open", () => {
      this._setStatus("connected");
      this._reconnectAttempts = 0;
      this.send("DU", { language: this.language });
      this._startHeartbeat();
    });
    socket.addEventListener("message", (ev) => this.ds.applyMessage(ev.data));
    socket.addEventListener("close", () => {
      this._stopHeartbeat();
      this._setStatus("disconnected");
      // Every drop clears the datastore now, manual or not (Gilles,
      // 2026-11-05: reversing issue #256's "stay frozen through a
      // reconnect" choice - everything that depended on this backend
      // should disappear from the UI the moment it's down, not linger
      // stale until a fresh dump lands). client-pattern.en.md's own rule
      // ("on any disconnection, the client must entirely clear its
      // datastore") actually already called for this; the frozen-view
      // exception was the deliberate deviation, now dropped.
      this.ds.reset();
      if (!this._manualClose) {
        // An unexpected drop - issue #256: several backends can be
        // running unattended in parallel, a silent one left disconnected
        // is much easier to miss than with a single backend actively
        // watched. Deliberately never gives up (an observatory backend
        // can come back any time, from a WiFi blip to someone rebooting
        // the Pi hours later) - removing it from the pool (already calls
        // disconnect()) is the actual way to stop retrying.
        this._scheduleReconnect();
      }
    });
    socket.addEventListener("error", () => {
      // "close" always follows "error" for a WebSocket; nothing extra to do.
    });
  }

  /** Exponential backoff, capped at _reconnectMaxMs, reset to the base
   * delay on connect() (a fresh attempt) or a successful "open" (so a
   * long struggle that eventually reconnects doesn't stay stuck at the
   * max delay for whatever drops next). */
  _scheduleReconnect() {
    const delay = Math.min(this._reconnectBaseMs * 2 ** this._reconnectAttempts, this._reconnectMaxMs);
    this._reconnectAttempts++;
    this._reconnectTimer = setTimeout(() => {
      this._reconnectTimer = null;
      this._openSocket();
    }, delay);
  }

  disconnect() {
    this._manualClose = true;
    if (this._reconnectTimer) { clearTimeout(this._reconnectTimer); this._reconnectTimer = null; }
    this._stopHeartbeat();
    if (this.socket) {
      // The "close" event handler above does the rest (status + ds.reset()
      // - unconditional there now, no need to flag _manualClose for it).
      this.socket.close();
    } else {
      // No live socket to close (mid-backoff wait, between attempts) - no
      // "close" event will ever fire to do it, so do that same cleanup
      // directly.
      this._setStatus("disconnected");
      this.ds.reset();
    }
  }

  _startHeartbeat() {
    this._stopHeartbeat();
    // The protocol doesn't require this (client-pattern.en.md: "Optional"),
    // but browsers/proxies commonly close idle WebSocket connections, so
    // core sends it unconditionally rather than leaving every UI to
    // reimplement the same 30s timer.
    this.heartbeatTimer = setInterval(() => this.send("XX", {}), this.heartbeatIntervalMs);
  }

  _stopHeartbeat() {
    if (this.heartbeatTimer) clearInterval(this.heartbeatTimer);
    this.heartbeatTimer = null;
  }

  /** Raw send: {[command]: payload}. Every method below is a thin wrapper around this. */
  send(command, payload) {
    if (!this.socket || this.socket.readyState !== WebSocket.OPEN) {
      console.warn("Cannot send, socket not open", command, payload);
      for (const fn of this._sendFailedListeners) { try { fn(command, payload); } catch (e) { console.error(e); } }
      return false;
    }
    this.socket.send(JSON.stringify({ [command]: payload }));
    return true;
  }

  _mp(moduleName, propName, extra) {
    return { m: { [moduleName]: { p: { [propName]: extra || {} } } } };
  }

  // ---- session ---------------------------------------------------------

  /** Not required by connect() to be called separately — connect() already sends it on open. Use this to re-request a fresh dump without reconnecting (e.g. after suspecting drift). */
  requestDump(language) { this.send("DU", { language: language || this.language }); }
  login(user, pw, language) { this.send("LO", { user, pw, language: language || this.language }); }
  setLanguage(language) { this.language = language; this.send("IL", { language }); }

  // ---- element writes ---------------------------------------------------

  /** directedit:true elements only — SV on a directedit:false element is rejected server-side. */
  setValue(moduleName, propName, elementName, value) {
    this.send("SV", this._mp(moduleName, propName, { e: { [elementName]: value } }));
  }
  /** Submit every editable element of a property at once. Mandatory for directedit:false elements, and must include *every* editable element or the backend applies nothing at all (client-messages.en.md). */
  setAll(moduleName, propName, values) {
    this.send("SA", this._mp(moduleName, propName, { e: values }));
  }
  /** Force-refresh one property (server replies with `ap`). */
  requestPropertyDump(moduleName, propName) {
    this.send("DP", this._mp(moduleName, propName, {}));
  }

  // ---- icon actions (preicon1/2, posticon1/2 on a property; preicon/posticon on an element) --

  /** slot: 1 -> I1 (preicon1), 2 -> I2 (preicon2), 3 -> I3 (posticon1), 4 -> I4 (posticon2). */
  clickPropertyIcon(slot, moduleName, propName) {
    this.send("I" + slot, this._mp(moduleName, propName, {}));
  }
  /** slot: 1 -> J1 (preicon), 2 -> J2 (posticon). */
  clickElementIcon(slot, moduleName, propName, elementName) {
    this.send("J" + slot, this._mp(moduleName, propName, { e: { [elementName]: {} } }));
  }

  // ---- profiles ----------------------------------------------------------

  loadProfile(moduleName, profile) { this.send("PL", { m: { [moduleName]: { profile } } }); }
  saveProfile(moduleName, profile) { this.send("PS", { m: { [moduleName]: { profile } } }); }

  // ---- grid ---------------------------------------------------------------

  gridCreate(moduleName, propName, values) { this.send("GC", this._mp(moduleName, propName, { e: values })); }
  gridUpdate(moduleName, propName, index, values) { this.send("GU", this._mp(moduleName, propName, { i: index, e: values })); }
  gridDelete(moduleName, propName, index) { this.send("GD", this._mp(moduleName, propName, { i: index })); }
  gridFetch(moduleName, propName, index) { this.send("GF", this._mp(moduleName, propName, { i: index })); }
  gridMoveUp(moduleName, propName, index) { this.send("GH", this._mp(moduleName, propName, { i: index })); }
  gridMoveDown(moduleName, propName, index) { this.send("GB", this._mp(moduleName, propName, { i: index })); }
  gridReset(moduleName, propName) { this.send("GR", this._mp(moduleName, propName, {})); }

  // ---- module lifecycle / configurations -----------------------------------

  loadConfiguration(name) { this.send("CL", { name }); }
  /** `setup` (optional): { equipment, optic, guideoptic } saved in CONFIGURATIONSETUPS; without it the saved setup is kept. */
  saveConfiguration(name, setup) {
    const body = { name };
    if (setup && setup.equipment) body.setup = setup;
    this.send("CS", body);
  }
  deleteConfiguration(name) { this.send("CD", { name }); }
  /** Creates `name` as a stored configuration with no modules - unlike saveConfiguration(), which always snapshots whatever is currently loaded. `setup`: same shape as saveConfiguration()'s own. Refused server-side if `name` already exists. */
  createConfiguration(name, setup) {
    const body = { name };
    if (setup && setup.equipment) body.setup = setup;
    this.send("CE", body);
  }
  /** Adds/updates one module entry of a stored configuration directly, without loading it or touching whatever module instance is currently running under `label` elsewhere. `globaloptic`/`globaldevices`/`globallocation` (all optional): applied the same way loadModule()'s own do, once loadConf() actually loads this entry. */
  addConfigurationModule(name, label, type, profile, globaloptic, globaldevices, globallocation) {
    const body = { name, label, type, profile: profile || "" };
    if (globaloptic) body.globaloptic = globaloptic;
    if (globaldevices) body.globaldevices = globaldevices;
    if (globallocation) body.globallocation = globallocation;
    this.send("CA", body);
  }
  /** Removes one module entry (by label) from a stored configuration directly, same reasoning as addConfigurationModule(). */
  removeConfigurationModule(name, label) { this.send("CK", { name, label }); }
  /** Updates just the equipment/optics setup of a stored configuration, without touching its module list - unlike saveConfiguration(), which always snapshots the live session. `setup`: same shape as saveConfiguration()'s own, equipment required. */
  updateConfigurationSetup(name, setup) { this.send("CU", { name, setup }); }
  /** `lib` must NOT carry the `libost` prefix that controllerdata.libraries' keys have — the server adds it (see client-messages.en.md's warning on ML). `globaloptic`/`globaldevices`/`globallocation` (all optional): applied to the freshly created module the same way picking them from its own panel afterward would - a silent no-op on a module with no matching property. */
  loadModule(lib, label, profile, globaloptic, globaldevices, globallocation) {
    const body = { lib, label };
    if (profile) body.profile = profile;
    if (globaloptic) body.globaloptic = globaloptic;
    if (globaldevices) body.globaldevices = globaldevices;
    if (globallocation) body.globallocation = globallocation;
    this.send("ML", body);
  }
  killModule(name) { this.send("MK", { name }); }
  /** Re-reads every installed module library's description and republishes controllerdata.libraries - for a library installed/replaced while the server is already running (client-messages.en.md#mr). */
  rescanModuleLibraries() { this.send("MR", {}); }

  // ---- inter-module query (documented for completeness — see client-messages.en.md#qy) --

  query(moduleName, queryName, params) {
    this.send("QY", { m: { [moduleName]: { query: queryName, params: params || {} } } });
  }

  // ---- files ---------------------------------------------------------------

  /** Server-wide: changes the watched folder for every connected client (controller.en.md). */
  selectFolder(folder) { this.send("FS", { folder }); }

  // ---- file export (controller.en.md#file-export) --------------------------

  /** Server-wide: adds/removes one webroot path from the export selection. */
  toggleSelectedItem(item, selected) { this.send("FA", { item, selected }); }
  /** Clears the whole export selection. */
  clearSelection() { this.send("FC", {}); }
  /** Snapshots the current selection and starts a new zip job; the selection itself is left untouched. */
  startZipExport() { this.send("FZ", {}); }

  // ---- logs (server-messages.en.md#lr) --------------------------------------

  /** Removes every logged message from the given emitters (module name, or a non-module context like "CT"/"GlobalDatastore"). The server answers with a full "lr" replace, not a local removal. */
  purgeLogs(sources) { this.send("LP", { sources }); }

  // ---- embedded INDI server control -----------------------------------------

  indiStart() { this.send("YA", {}); }
  indiStop() { this.send("YZ", {}); }
  indiLoadDriver(binary) { this.send("YL", { driver: binary }); }
  indiReloadDriver(binary) { this.send("YR", { driver: binary }); }
  indiStopDriver(binary) { this.send("YS", { driver: binary }); }
  indiConnectDriver(binary) { this.send("YC", { driver: binary }); }
  indiDisconnectDriver(binary) { this.send("YD", { driver: binary }); }
  // Equipment rig = one row of GlobalDatastore "equipments". Start runs
  // the indiserver if needed, starts every driver of the rig and connects
  // its devices; the started rig is in controllerdata "activeequipment".
  indiStartEquipment(name) { this.send("YE", { name }); }
  indiStopEquipment(name) { this.send("YF", { name }); }
  // Hardware auto-detect (issue #282). Tier 1: scans connected USB
  // devices against known vendor/product udev rules and starts whatever
  // driver matches, no user input needed.
  indiStartAndScan() { this.send("YX", {}); }
  // Tier 2: lists currently connected USB-serial devices (controllerdata
  // "serialdevices") for manual pairing - a generic adapter's own
  // idVendor/idProduct says nothing about what's wired to it.
  indiListSerialDevices() { this.send("YQ", {}); }
  // Confirms a tier 2 pairing (pairingKey/devnode from a "serialdevices"
  // entry) - the server starts the driver and remembers the pairing for
  // every later scan.
  indiPairSerialDevice(key, port, binary) { this.send("YW", { key, port, binary }); }
  // Forgets a tier 2 pairing - the driver already running, if any, is
  // untouched (same convention as deleteConfiguration: only the saved
  // record goes away, stop it separately if that is also wanted).
  indiUnpairSerialDevice(key) { this.send("YV", { key }); }
  // Diagnostic taskmanager (issue #272) - kills a raw OS-level
  // indiserver/indi_* process by PID, independent of _indiserver mode.
  indiKillProcess(pid) { this.send("YT", { pid }); }
}
