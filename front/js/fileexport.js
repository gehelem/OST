// js/fileexport.js — File export panel (controller.en.md#file-export):
// browse the webroot, pick files and/or folders, zip them server-side,
// download the result. Embedded as a GlobalDatastore settings-screen
// section (templates/globaldatastore.js), not its own dialog - the
// selection, the file/folder lists and the zip job list are all
// server-wide state (same caveat as selectFolder() itself - not scoped
// to this panel or to one client), so this just renders whatever the
// datastore currently holds; the caller's own `scope` covers its
// subscriptions, same as every other GlobalDatastore section.
//
// Folders render as an expand/collapse tree (filetree.js's
// buildFolderTree(), shared with fileselectdialog.js), a selection
// checkbox on each row alongside the usual navigate-into-it button.

import { el, icon } from "./dom.js";
import { t } from "./i18n.js";
import { mediaUrl as buildMediaUrl } from "../core/index.js";
import { buildFolderTree } from "./filetree.js";

export function buildFileExportPanel(client, scope) {
  const root = el("div", { class: "file-export-panel" });

  const foldersCol = el("div", { class: "file-export-folders" });
  const filesCol = el("div", { class: "file-export-files" });
  const browser = el("div", { class: "file-export-browser" }, [foldersCol, filesCol]);
  const selectionBar = el("div", { class: "file-export-selection-bar" });
  const jobsList = el("div", { class: "file-export-jobs-list" });
  const jobsSection = el("div", { class: "file-export-jobs" }, [
    el("h4", { text: t("fileexport.jobsHeading") }),
    jobsList,
  ]);
  root.append(browser, selectionBar, jobsSection);

  // Mirrors whatever FA/FC last reported, read fresh by renderFolders()/
  // renderFiles() below - kept local only so a late files/folders update
  // doesn't have to go fetch it itself.
  let selection = [];

  // Tree UI state (which rows are expanded, which folder is the one
  // currently browsed) - purely local display aids, same reasoning as
  // fileselectdialog.js's own (see its header comment): the selection
  // checkbox below is the real, server-held state this panel is about,
  // these two are not. Root starts expanded so top-level folders show
  // without an extra click.
  const expanded = new Set([""]);
  let activePath = "";

  function toggleExpand(path) {
    if (expanded.has(path)) expanded.delete(path); else expanded.add(path);
    renderFolders(client.get(filesTopic));
  }

  function renderFolderRow(node, depth, container) {
    const hasChildren = node.children.size > 0;
    const row = el("div", { class: "file-tree-row" });
    row.style.paddingLeft = (depth * 16) + "px";
    const toggle = hasChildren
      ? el("button", { class: "file-tree-toggle", type: "button" }, [icon(expanded.has(node.path) ? "expand_more" : "chevron_right", { small: true })])
      : el("span", { class: "file-tree-toggle-spacer" });
    if (hasChildren) toggle.addEventListener("click", (ev) => { ev.stopPropagation(); toggleExpand(node.path); });
    const cb = el("input", { type: "checkbox" });
    cb.checked = selection.includes(node.path);
    cb.addEventListener("change", () => client.toggleSelectedItem(node.path, cb.checked));
    const label = el("button", {
      class: "btn-link file-tree-label" + (node.path === activePath ? " active" : ""), type: "button",
    }, [icon("folder", { small: true }), node.path === "" ? t("fileexport.root") : node.name]);
    label.addEventListener("click", () => { activePath = node.path; client.selectFolder(node.path); });
    row.append(toggle, cb, label);
    container.appendChild(row);
    if (hasChildren && expanded.has(node.path)) {
      for (const child of [...node.children.values()].sort((a, b) => a.name.localeCompare(b.name))) {
        renderFolderRow(child, depth + 1, container);
      }
    }
  }

  function renderFolders(files) {
    foldersCol.innerHTML = "";
    foldersCol.appendChild(el("div", { class: "muted small", text: t("fileexport.foldersHeading") }));
    const tree = el("div", { class: "file-tree" });
    renderFolderRow(buildFolderTree(files.folders), 0, tree);
    foldersCol.appendChild(tree);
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

  return root;
}
