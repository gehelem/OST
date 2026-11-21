// js/filetree.js — turns the webroot's flat folder list (controller.en.md
// #fichiers' own "folders": every sub-path, not nested) into a tree.
// Shared by fileexport.js (GlobalDatastore's file-export panel) and
// fileselectdialog.js (Inspector's file-select dialog) - the app's two
// folder browsers, each rendering the result its own way (one adds a
// selection checkbox per row, the other highlights the active folder).

export function buildFolderTree(folders) {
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
