const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('dandan', {
  saveWav: (suggestedName, bytes) => ipcRenderer.invoke('save-wav', { suggestedName, bytes }),
  saveWavTo: (path, bytes) => ipcRenderer.invoke('save-wav-to', { path, bytes }),
  audioOpen: () => ipcRenderer.invoke('audio-open'),
  audioRead: (path) => ipcRenderer.invoke('audio-read', { path }),
  projectSave: (json, suggestedName, forceDialog) => ipcRenderer.invoke('project-save', { json, suggestedName, forceDialog }),
  projectAutosave: (json) => ipcRenderer.invoke('project-autosave', { json }),
  projectAutoRead: () => ipcRenderer.invoke('project-autoread'),
  projectOpen: () => ipcRenderer.invoke('project-open'),
  projectWriteTo: (json, path) => ipcRenderer.invoke('project-write-to', { json, path }),
  projectReadFrom: (path) => ipcRenderer.invoke('project-read-from', { path }),
  capture: () => ipcRenderer.invoke('capture'),
  platform: process.platform
});
