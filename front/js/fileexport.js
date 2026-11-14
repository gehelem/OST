// js/fileexport.js — File export dialog (controller.en.md#file-export):
// browse the webroot, pick files and/or folders, zip them server-side,
// download the result. The selection, the file/folder lists and the zip
// job list are all server-wide state (same caveat as selectFolder() itself
// - not scoped to this dialog or to one client), so this just renders
// whatever the datastore currently holds and lets several open dialogs
// (even across clients) stay in sync for free.

import { el, icon, iconButton } from "./dom.js";
import { t } from "./i18n.js";
import { mediaUrl as buildMediaUrl } from "../core/index.js";

let dialogOpen = false;

export function openFileExportDialog(client) {
  if (dialogOpen) return;
  dialogOpen = true;

  const scope = client.scope();
  const overlay = el("div", { class: "dialog-overlay" });
  const dialog = el("div", { class: "dialog file-export-dialog" });
  const close = () => { dialogOpen = false; scope.dispose(); overlay.remove(); };
  dialog.appendChild(el("div", { class: "dialog-header" }, [
    el("h3", { text: t("fileexport.title") }),
    iconButton("close", t("common.close"), close),
  ]));

  const foldersCol = el("div", { class: "file-export-folders" });
  const filesCol = el("div", { class: "file-export-files" });
  const browser = el("div", { class: "file-export-browser" }, [foldersCol, filesCol]);
  const selectionBar = el("div", { class: "file-export-selection-bar" });
  const jobsList = el("div", { class: "file-export-jobs-list" });
  const jobsSection = el("div", { class: "file-export-jobs" }, [
    el("h4", { text: t("fileexport.jobsHeading") }),
    jobsList,
  ]);
  dialog.appendChild(el("div", { class: "file-export-body" }, [browser, selectionBar, jobsSection]));

  overlay.appendChild(dialog);
  overlay.addEventListener("click", (ev) => { if (ev.target === overlay) close(); });
  document.getElementById("dialog-root").appendChild(overlay);

  // Mirrors whatever FA/FC last reported, read fresh by renderFolders()/
  // renderFiles() below - kept local only so a late files/folders update
  // doesn't have to go fetch it itself.
  let selection = [];

  function renderFolders(files) {
    foldersCol.innerHTML = "";
    foldersCol.appendChild(el("div", { class: "muted small", text: t("fileexport.foldersHeading") }));
    for (const folder of [...files.folders].sort()) {
      const row = el("div", { class: "file-export-row" });
      const cb = el("input", { type: "checkbox" });
      cb.checked = selection.includes(folder);
      cb.addEventListener("change", () => client.toggleSelectedItem(folder, cb.checked));
      const label = el("button", { class: "btn-link", type: "button" }, folder === "" ? t("fileexport.root") : folder);
      label.addEventListener("click", () => client.selectFolder(folder));
      row.append(cb, label);
      foldersCol.appendChild(row);
    }
  }

  function renderFiles(files) {
    filesCol.innerHTML = "";
    filesCol.appendChild(el("div", { class: "muted small", text: t("fileexport.filesHeading") }));
    if (files.files.length === 0)
    {
      filesCol.appendChild(el("div", { class: "muted small", text: t("fileexport.emptyFolder") }));
    }
    for (const file of [...files.files].sort()) {
      const row = el("div", { class: "file-export-row" });
      const cb = el("input", { type: "checkbox" });
      cb.checked = selection.includes(file);
      cb.addEventListener("change", () => client.toggleSelectedItem(file, cb.checked));
      row.append(cb, el("span", { text: file.split("/").pop() }));
      filesCol.appendChild(row);
    }
  }

  function renderSelectionBar() {
    selectionBar.innerHTML = "";
    selectionBar.appendChild(el("span", { class: "muted small", text: t("fileexport.selectionCount", { count: String(selection.length) }) }));
    const clearBtn = el("button", { class: "btn btn-sm", text: t("fileexport.clearSelection") });
    clearBtn.disabled = selection.length === 0;
    clearBtn.addEventListener("click", () => client.clearSelection());
    const zipBtn = el("button", { class: "btn btn-sm btn-primary", text: t("fileexport.zipSelection") });
    zipBtn.disabled = selection.length === 0;
    zipBtn.addEventListener("click", () => client.startZipExport());
    selectionBar.append(clearBtn, zipBtn);
  }

  function renderJobs(jobs) {
    jobsList.innerHTML = "";
    const list = jobs || [];
    if (list.length === 0) {
      jobsList.appendChild(el("div", { class: "muted small", text: t("fileexport.noJobs") }));
      return;
    }
    for (const job of [...list].sort((a, b) => b.createdat - a.createdat)) {
      const row = el("div", { class: "file-export-job-row" });
      row.appendChild(el("span", { class: "mono small", text: "#" + job.id }));
      if (job.state === "running") {
        row.appendChild(el("span", { class: "muted small", text: t("fileexport.jobRunning") }));
      } else if (job.state === "done") {
        row.appendChild(el("a", { href: buildMediaUrl(client.mediaBaseUrl, job.link), target: "_blank", class: "btn-link" }, [
          icon("download", { small: true }), t("fileexport.jobDownload"),
        ]));
      } else {
        row.appendChild(el("span", { class: "muted small", text: t("fileexport.jobError") }));
      }
      jobsList.appendChild(row);
    }
  }

  const filesTopic = client.topics.files();
  scope.subscribe(filesTopic, (files) => { renderFolders(files); renderFiles(files); });
  scope.subscribe(client.topics.controllerData("selecteditems"), (items) => {
    selection = items || [];
    renderFolders(client.get(filesTopic));
    renderFiles(client.get(filesTopic));
    renderSelectionBar();
  });
  scope.subscribe(client.topics.controllerData("zipjobs"), renderJobs);
}
