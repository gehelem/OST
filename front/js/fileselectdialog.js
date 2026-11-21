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

export function openFileSelectDialog(client, moduleName, title) {
  const overlay = el("div", { class: "dialog-overlay" });
  const closeBtn = el("button", { class: "btn-icon", title: t("common.close"), onclick: () => close() }, [icon("close")]);

  const foldersCol = el("div", { class: "file-export-folders" });
  const filesCol = el("div", { class: "file-export-files" });
  const browser = el("div", { class: "file-export-browser" }, [foldersCol, filesCol]);

  function renderFolders(files) {
    foldersCol.innerHTML = "";
    foldersCol.appendChild(el("div", { class: "muted small", text: t("fileexport.foldersHeading") }));
    for (const folder of [...files.folders].sort()) {
      const label = el("button", { class: "btn-link", type: "button" }, [
        icon("folder", { small: true }), folder === "" ? t("fileexport.root") : folder,
      ]);
      label.addEventListener("click", () => client.selectFolder(folder));
      foldersCol.appendChild(el("div", { class: "file-export-row" }, [label]));
    }
  }

  function renderFiles(files) {
    filesCol.innerHTML = "";
    filesCol.appendChild(el("div", { class: "muted small", text: t("fileexport.filesHeading") }));
    if (files.files.length === 0) {
      filesCol.appendChild(el("div", { class: "muted small", text: t("fileexport.emptyFolder") }));
    }
    for (const file of [...files.files].sort()) {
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
  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.getElementById("dialog-root").appendChild(overlay);
}
