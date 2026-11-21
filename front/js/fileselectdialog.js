// js/fileselectdialog.js — "pick a file to reload" modal (inspector's
// "fileselect" property, see inspector.json / inspector.cpp's J2 handler).
//
// Same webroot folder/file browser as fileexport.js (controller.en.md#file-
// export and #fichiers), reusing its live "files" topic and its selectFolder()
// command - so navigation is restricted to the webroot exactly the same way
// (server-side, Controller::selectFolder's own canonical-path check), with
// the same server-wide-selection caveat (fileexport.js's own header comment)
// applying to the folder browse position, not to anything this dialog itself
// picks. Unlike fileexport.js this is single-select and modal (plain
// .dialog-overlay/.dialog shell, same as credits.js): clicking a file sets
// the module's "fileselect"/"name" element and immediately fires its
// posticon (J2) click, instead of building up a multi-item selection.
//
// Reuses fileexport.js's own i18n keys for the folder/file list chrome
// (headings, root label, empty-folder message) - generic text, no reason to
// duplicate it under a fileselectdialog.* key just for this second caller.

import { el, icon } from "./dom.js";
import { t } from "./i18n.js";

// Only what Inspector::loadImageFromFits() can actually open (libs/fileio.cpp
// loadFits() - plain cfitsio, no other-format fallback for this call path) -
// same suffix set as fileio.cpp's own loadImage()/loadImageBufferOnly() and
// stacker.cpp's incoming-file filter, lowercased the same way.
const SUPPORTED_EXTENSIONS = ["fits", "fit"];
function isSupportedFile(path) {
  const ext = path.split(".").pop().toLowerCase();
  return SUPPORTED_EXTENSIONS.includes(ext);
}

// Remembers the user's own resize (native CSS `resize: both`, see
// components.css) across dialog opens - same "ostcore-ui3:" localStorage
// prefix as panels.js's own layout persistence, but its own single key:
// there's only one of these dialogs, no (scope, id) pair to key it by.
const SIZE_KEY = "ostcore-ui3:dialog-size:fileselect";
function loadSize() {
  try { return JSON.parse(localStorage.getItem(SIZE_KEY)) || null; } catch (e) { return null; }
}
function saveSize(w, h) {
  try { localStorage.setItem(SIZE_KEY, JSON.stringify({ w, h })); } catch (e) { /* ignore */ }
}

// `folders` (controller.en.md#fichiers) is a flat list of every webroot
// sub-path, not a tree - each is split into its own chain of path segments
// here, deduping shared prefixes along the way (two folders under the same
// parent both walk through, and reuse, that parent's own node).
function buildFolderTree(folders) {
  const root = { name: "", path: "", children: new Map() };
  for (const folder of folders) {
    if (!folder) continue;
    let node = root;
    let acc = "";
    for (const part of folder.split("/").filter(Boolean)) {
      acc += "/" + part;
      if (!node.children.has(acc)) node.children.set(acc, { name: part, path: acc, children: new Map() });
      node = node.children.get(acc);
    }
  }
  return root;
}

export function openFileSelectDialog(client, moduleName, title) {
  const overlay = el("div", { class: "dialog-overlay" });
  const closeBtn = el("button", { class: "btn-icon", title: t("common.close"), onclick: () => close() }, [icon("close")]);

  const foldersCol = el("div", { class: "file-export-folders" });
  const filesCol = el("div", { class: "file-export-files" });
  const browser = el("div", { class: "file-export-browser" }, [foldersCol, filesCol]);

  // Local-only UI state (which rows are expanded, which folder's own
  // button is highlighted) - not the authoritative selection, which stays
  // the server-wide `selectedfolder` this dialog never reads back (same
  // reasoning as fileexport.js's own header comment); just a display aid
  // for whoever is driving THIS dialog. Root starts expanded so the
  // top-level folders are visible without an extra click.
  const expanded = new Set([""]);
  let activePath = "";

  function toggleExpand(path) {
    if (expanded.has(path)) expanded.delete(path); else expanded.add(path);
    renderFolders(client.get(filesTopic));
  }

  function selectFolderPath(path) {
    activePath = path;
    client.selectFolder(path);
  }

  function renderTreeRow(node, depth, container) {
    const hasChildren = node.children.size > 0;
    const row = el("div", { class: "file-tree-row" });
    row.style.paddingLeft = (depth * 16) + "px";
    const toggle = hasChildren
      ? el("button", { class: "file-tree-toggle", type: "button" }, [icon(expanded.has(node.path) ? "expand_more" : "chevron_right", { small: true })])
      : el("span", { class: "file-tree-toggle-spacer" });
    if (hasChildren) toggle.addEventListener("click", (ev) => { ev.stopPropagation(); toggleExpand(node.path); });
    const label = el("button", {
      class: "btn-link file-tree-label" + (node.path === activePath ? " active" : ""), type: "button",
    }, [icon("folder", { small: true }), node.path === "" ? t("fileexport.root") : node.name]);
    label.addEventListener("click", () => selectFolderPath(node.path));
    row.append(toggle, label);
    container.appendChild(row);
    if (hasChildren && expanded.has(node.path)) {
      for (const child of [...node.children.values()].sort((a, b) => a.name.localeCompare(b.name))) {
        renderTreeRow(child, depth + 1, container);
      }
    }
  }

  function renderFolders(files) {
    foldersCol.innerHTML = "";
    foldersCol.appendChild(el("div", { class: "muted small", text: t("fileexport.foldersHeading") }));
    const tree = el("div", { class: "file-tree" });
    renderTreeRow(buildFolderTree(files.folders), 0, tree);
    foldersCol.appendChild(tree);
  }

  function renderFiles(files) {
    filesCol.innerHTML = "";
    filesCol.appendChild(el("div", { class: "muted small", text: t("fileexport.filesHeading") }));
    const supported = files.files.filter(isSupportedFile);
    if (supported.length === 0) {
      filesCol.appendChild(el("div", { class: "muted small", text: t("fileexport.emptyFolder") }));
    }
    for (const file of supported.sort()) {
      const label = el("button", { class: "btn-link", type: "button" }, [
        icon("insert_drive_file", { small: true }), file.split("/").pop(),
      ]);
      label.addEventListener("click", () => selectFile(file));
      filesCol.appendChild(el("div", { class: "file-export-row" }, [label]));
    }
  }

  // Sets the value then clicks the element's own posticon (J2, same
  // slot/convention as every other posticon - connection.js's
  // clickElementIcon()) - inspector.cpp's onExternalEvent() reads the
  // value back off the property itself, it does not take it from this
  // SV's own payload, so the SV has to land first.
  function selectFile(path) {
    client.setValue(moduleName, "fileselect", "name", path);
    client.clickElementIcon(2, moduleName, "fileselect", "name");
    close();
  }

  function close() {
    unsub();
    resizeObserver.disconnect();
    clearTimeout(resizeSaveTimer);
    overlay.remove();
  }

  const filesTopic = client.topics.files();
  const unsub = client.subscribe(filesTopic, (files) => { renderFolders(files); renderFiles(files); });
  renderFolders(client.get(filesTopic));
  renderFiles(client.get(filesTopic));

  const dialog = el("div", { class: "dialog file-select-dialog" }, [
    el("div", { class: "panel-header-row" }, [el("h3", { text: title }), closeBtn]),
    browser,
  ]);
  const savedSize = loadSize();
  if (savedSize) {
    dialog.style.width = savedSize.w + "px";
    dialog.style.height = savedSize.h + "px";
  }
  // Debounced (not saved on every intermediate frame of the drag) - same
  // "only once the interaction settles" intent as panels.js's own resize
  // handle, which only persists on its drag's mouseup; a native CSS resize
  // gives no such single end event, ResizeObserver fires throughout the
  // drag instead, hence the timer.
  let resizeSaveTimer = null;
  const resizeObserver = new ResizeObserver(() => {
    clearTimeout(resizeSaveTimer);
    resizeSaveTimer = setTimeout(() => {
      const r = dialog.getBoundingClientRect();
      saveSize(Math.round(r.width), Math.round(r.height));
    }, 200);
  });
  resizeObserver.observe(dialog);

  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.getElementById("dialog-root").appendChild(overlay);
}
