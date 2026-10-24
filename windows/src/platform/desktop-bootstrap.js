import {createDesktopPort} from './desktop-port.mjs';
// Electron's contextBridge property is immutable; keep the frontend port separate.
export const desktop=createDesktopPort(window.desktop);
window.addEventListener('pagehide',()=>desktop.dispose(),{once:true});
