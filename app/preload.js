const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('dandan', {
  saveWav: (suggestedName, bytes) => ipcRenderer.invoke('save-wav', { suggestedName, bytes }),
  capture: () => ipcRenderer.invoke('capture'),
  platform: process.platform
});
