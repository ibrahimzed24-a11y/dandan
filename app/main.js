// Dandan desktop shell. One window, the renderer does the work, the main process
// only owns the window and the two things a browser page cannot do: write a WAV to
// the disk where the user chose, and hand back the path.
const { app, BrowserWindow, ipcMain, dialog } = require('electron');
const fs = require('node:fs/promises');
const os = require('node:os');
const path = require('node:path');

let win = null;

function createWindow() {
  win = new BrowserWindow({
    width: 1440,
    height: 1030,
    minWidth: 1180,
    minHeight: 820,
    backgroundColor: '#5F6F94',
    title: 'Dandan',
    show: false,
    // The faceplate is 1440 wide and a CI runner's screen is 1024, so macOS would
    // clamp the window and the capture would come back clipped. This lets the window
    // exist at its real size even when the display is smaller.
    enableLargerThanScreen: process.platform === 'darwin',
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false
    }
  });
  win.once('ready-to-show', () => win.show());
  const view = process.env.DANDAN_VIEW === 'mix' ? '?view=mix' : '';
  win.loadFile(path.join(__dirname, 'src', 'daw', 'index.html'), { search: view });
}

ipcMain.handle('save-wav', async (event, { suggestedName, bytes }) => {
  const { canceled, filePath } = await dialog.showSaveDialog(win, {
    title: 'Export WAV',
    defaultPath: suggestedName || 'dandan.wav',
    filters: [{ name: 'WAV audio', extensions: ['wav'] }]
  });
  if (canceled || !filePath) return { saved: false };
  await fs.writeFile(filePath, Buffer.from(bytes));
  const stat = await fs.stat(filePath);
  return { saved: true, path: filePath, size: stat.size };
});

// Project files. The renderer owns the document; the main process only reads and
// writes it, so a project is plain JSON on disk that can be diffed or repaired.
function autosavePath() {
  return path.join(app.getPath('userData'), 'autosave.dandan.json');
}

ipcMain.handle('project-save', async (event, { json, suggestedName, forceDialog }) => {
  let target = autosavePath();
  if (forceDialog) {
    const { canceled, filePath } = await dialog.showSaveDialog(win, {
      title: 'Save project',
      defaultPath: suggestedName || 'untitled.dandan.json',
      filters: [{ name: 'Dandan project', extensions: ['json'] }]
    });
    if (canceled || !filePath) return { saved: false };
    target = filePath;
  }
  await fs.mkdir(path.dirname(target), { recursive: true });
  await fs.writeFile(target, json, 'utf8');
  const stat = await fs.stat(target);
  return { saved: true, path: target, size: stat.size };
});

ipcMain.handle('project-autosave', async (event, { json }) => {
  const target = autosavePath();
  await fs.mkdir(path.dirname(target), { recursive: true });
  await fs.writeFile(target, json, 'utf8');
  return { saved: true, path: target };
});

ipcMain.handle('project-autoread', async () => {
  try {
    const json = await fs.readFile(autosavePath(), 'utf8');
    return { found: true, json };
  } catch {
    return { found: false };
  }
});

ipcMain.handle('project-open', async () => {
  const { canceled, filePaths } = await dialog.showOpenDialog(win, {
    title: 'Open project',
    properties: ['openFile'],
    filters: [{ name: 'Dandan project', extensions: ['json'] }]
  });
  if (canceled || !filePaths.length) return { opened: false };
  const json = await fs.readFile(filePaths[0], 'utf8');
  return { opened: true, path: filePaths[0], json };
});

ipcMain.handle('project-write-to', async (event, { json, path: target }) => {
  await fs.mkdir(path.dirname(target), { recursive: true });
  await fs.writeFile(target, json, 'utf8');
  return { saved: true, path: target };
});

ipcMain.handle('project-read-from', async (event, { path: target }) => {
  try {
    const json = await fs.readFile(target, 'utf8');
    return { found: true, json };
  } catch {
    return { found: false };
  }
});

// Audio files: the dialog picks one, the renderer decodes it with the Web Audio
// decoder, so the app does not carry its own file-format zoo.
ipcMain.handle('audio-open', async () => {
  const { canceled, filePaths } = await dialog.showOpenDialog(win, {
    title: 'Import audio',
    properties: ['openFile'],
    filters: [{ name: 'Audio', extensions: ['wav', 'aif', 'aiff', 'mp3', 'm4a', 'flac', 'ogg'] }]
  });
  if (canceled || !filePaths.length) return { opened: false };
  const data = await fs.readFile(filePaths[0]);
  return { opened: true, path: filePaths[0], bytes: Array.from(data) };
});

ipcMain.handle('audio-read', async (event, { path: target }) => {
  try {
    const data = await fs.readFile(target);
    return { opened: true, path: target, bytes: Array.from(data) };
  } catch {
    return { opened: false };
  }
});

// The headless self-test cannot answer a save dialog, so it writes where it is
// told. Nothing in the app's own export path uses this.
ipcMain.handle('save-wav-to', async (event, { path: out, bytes }) => {
  await fs.writeFile(out, Buffer.from(bytes));
  const stat = await fs.stat(out);
  return { saved: true, path: out, size: stat.size };
});

// A headless screenshot mode, so the build can be looked at without a person at the
// keyboard. It renders the real window and writes the PNG it captured.
ipcMain.handle('capture', async () => {
  const image = await win.webContents.capturePage();
  const out = process.env.DANDAN_CAPTURE || path.join(app.getPath('pictures'), 'dandan.png');
  await fs.writeFile(out, image.toPNG());
  return out;
});


// The window on a CI runner is clamped to the runner's screen, so a plain
// capturePage comes back cropped. The devtools protocol renders the page at its
// real 1440 width and screenshots beyond the visible viewport instead.
async function captureWindow(target) {
  let png = null;
  try {
    const dbg = win.webContents.debugger;
    if (!dbg.isAttached()) dbg.attach('1.3');
    await dbg.sendCommand('Emulation.setDeviceMetricsOverride', {
      width: 1440, height: 1030, deviceScaleFactor: 1, mobile: false
    });
    await new Promise((r) => setTimeout(r, 500));
    const shot = await dbg.sendCommand('Page.captureScreenshot', {
      format: 'png', captureBeyondViewport: true, fromSurface: true
    });
    png = Buffer.from(shot.data, 'base64');
  } catch (err) {
    console.log('CAPTURE-FALLBACK', String(err));
  }
  if (!png) png = (await win.webContents.capturePage()).toPNG();
  await fs.writeFile(target, png);
  return target;
}

app.whenReady().then(async () => {
  createWindow();
  // The arrangement window's own headless check: open, play a moment, export the
  // timeline to a WAV. The workflow runs this before it builds the dmg.
  if (process.env.DANDAN_DAW_TEST) {
    win.webContents.once('did-finish-load', async () => {
      const target = JSON.stringify(process.env.DANDAN_DAW_TEST);
      const result = await win.webContents.executeJavaScript(`window.dandanDawSelfTest(${target})`);
      await fs.writeFile(process.env.DANDAN_DAW_TEST, Buffer.from(result.bytes));
      const stat = await fs.stat(process.env.DANDAN_DAW_TEST);
      console.log('DAWTEST', JSON.stringify({ ...result.info, path: process.env.DANDAN_DAW_TEST, size: stat.size }));
      app.quit();
    });
  }
  if (process.env.DANDAN_EXPORT_TEST) {
    win.webContents.once('did-finish-load', async () => {
      const result = await win.webContents.executeJavaScript('window.dandanSelfTest()');
      await fs.writeFile(process.env.DANDAN_EXPORT_TEST, Buffer.from(result.bytes));
      const stat = await fs.stat(process.env.DANDAN_EXPORT_TEST);
      console.log('SELFTEST', JSON.stringify({ ...result.info, path: process.env.DANDAN_EXPORT_TEST, size: stat.size }));
      app.quit();
    });
  }
  if (process.env.DANDAN_DUMP) {
    win.webContents.once('did-finish-load', async () => {
      await new Promise((r) => setTimeout(r, 1500));
      const rects = await win.webContents.executeJavaScript(`(() => {
        const pick = (sel) => [...document.querySelectorAll(sel)].map((el) => {
          const r = el.getBoundingClientRect();
          return { sel, cls: el.className, x: Math.round(r.x), y: Math.round(r.y), w: Math.round(r.width), h: Math.round(r.height) };
        });
        return [...pick('.th'), ...pick('.th-top'), ...pick('.th .strip'), ...pick('.th .mini'), ...pick('.th .fader'), ...pick('.th .fader input'), ...pick('.track-headers')];
      })()`);
      console.log('DUMP', JSON.stringify(rects, null, 1));
      app.quit();
    });
  }
  // Two pictures taken while the transport is running, so the playhead and the
  // master ladder are evidence of playback rather than a still of a stopped app.
  // Drives the piano roll the way a person would, then reports what the project
  // holds, so the editor is checked by its effect rather than by its code.
  if (process.env.DANDAN_IMPORT_TEST) {
    win.webContents.once('did-finish-load', async () => {
      await new Promise((r) => setTimeout(r, 1400));
      try {
        const target = JSON.stringify(process.env.DANDAN_IMPORT_TEST);
        const result = await win.webContents.executeJavaScript(`window.dandanDawImportTest(${target})`);
        console.log('IMPORTTEST', JSON.stringify(result));
      } catch (err) {
        console.log('IMPORTTEST-ERROR', String(err));
      }
      app.quit();
    });
  }
  if (process.env.DANDAN_STATE) {
    win.webContents.once('did-finish-load', async () => {
      await new Promise((r) => setTimeout(r, 1600));
      const st = await win.webContents.executeJavaScript('window.dandanDawState()');
      console.log('STATE', JSON.stringify(st));
      app.quit();
    });
  }
  if (process.env.DANDAN_UNDO_TEST) {
    win.webContents.once('did-finish-load', async () => {
      await new Promise((r) => setTimeout(r, 1200));
      try {
        const target = JSON.stringify(process.env.DANDAN_UNDO_TEST);
        const result = await win.webContents.executeJavaScript(`window.dandanDawUndoTest(${target})`);
        console.log('UNDOTEST', JSON.stringify(result));
      } catch (err) {
        console.log('UNDOTEST-ERROR', String(err));
      }
      app.quit();
    });
  }
  if (process.env.DANDAN_EDIT_TEST) {
    win.webContents.once('did-finish-load', async () => {
      await new Promise((r) => setTimeout(r, 1200));
      try {
        const result = await win.webContents.executeJavaScript(`(async () => {
          const grid = document.getElementById('rollgrid');
          const box = grid.getBoundingClientRect();
          const before = window.dandanDawNoteCount();
          grid.dispatchEvent(new MouseEvent('mousedown', {
            clientX: box.left + box.width * 0.4,
            clientY: box.top + box.height * 0.5,
            bubbles: true
          }));
          await new Promise((r) => setTimeout(r, 150));
          const after = window.dandanDawNoteCount();
          const notes = window.dandanDawNotes();
          return { before, after, notes };
        })()`);
        console.log('EDITTEST', JSON.stringify(result));
      } catch (err) {
        console.log('EDITTEST-ERROR', String(err));
      }
      app.quit();
    });
  }
  if (process.env.DANDAN_PLAY_CAPTURE) {
    win.webContents.once('did-finish-load', async () => {
      await new Promise((r) => setTimeout(r, 1200));
      await win.webContents.executeJavaScript('window.dandanDawPlay()');
      await new Promise((r) => setTimeout(r, 1400));
      const p1 = `${process.env.DANDAN_PLAY_CAPTURE}-1.png`;
      await captureWindow(p1);
      const f1 = await win.webContents.executeJavaScript('window.dandanDawPosition()');
      await new Promise((r) => setTimeout(r, 2600));
      const p2 = `${process.env.DANDAN_PLAY_CAPTURE}-2.png`;
      await captureWindow(p2);
      const f2 = await win.webContents.executeJavaScript('window.dandanDawPosition()');
      console.log('PLAYCAPTURE', JSON.stringify({ p1, f1, p2, f2 }));
      app.quit();
    });
  }
  if (process.env.DANDAN_CAPTURE) {
    win.webContents.once('did-finish-load', async () => {
      await new Promise((resolve) => setTimeout(resolve, 2500));
      await captureWindow(process.env.DANDAN_CAPTURE);
      console.log('CAPTURE', process.env.DANDAN_CAPTURE);
      app.quit();
    });
  }

  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});
