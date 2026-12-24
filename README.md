# com.projectbavn.spotify

Native Spotify thin client for Renault MediaNav (i.MX6, Qt 5.6.2, LAF 2.0, Wayland IVI).

- **Spotify Connect** via static ARMv7 `librespot` (`MediaNav`) with persistent session cache.
- **Library, Playlists & Search** via Spotify Web API + PKCE QR login (`http://<IP>:47106/callback`).
- Designed for `800×480` with the global `ProjectBavnShell` StatusBar (`48 px` top inset) and 68 px CarPlay-style sidebar dock.
