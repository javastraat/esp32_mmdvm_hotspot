/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

/*
 * system_sdcard.h - SD Card Management Page
 *
 * Provides interface for:
 * - Viewing SD card status and files
 * - Managing database files (CSV and SQLite)
 * - File browser with upload, delete and mkdir
 * - DMR Radio ID search
 */

#ifndef WEB_SYSTEM_SDCARD_H
#define WEB_SYSTEM_SDCARD_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"

String getSystemSdcardPageHTML()
{
  HtmlOut html;
  html.reserve(42000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>SD Card Management</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("system-sdcard");

  html += "<div class='container'>";
  html += "<h1>SD Card Management</h1>";
  html += "<p>Configure and monitor the SD card used for logging and file storage.</p>";
  html += "<div class='admin-grid'>";

  // Card 1: SD Card Status
  html += "<div class='card'>";
  html += "<h3>SD Card Status</h3>";
  html += "<div id='sd-status-content'>";
  html += "  <div class='metric'><span class='metric-label'>Status:</span><span class='metric-value' id='card-status'>Checking...</span></div>";
  html += "  <div class='metric'><span class='metric-label'>Card Type:</span><span class='metric-value' id='card-type'>-</span></div>";
  html += "  <div class='metric'><span class='metric-label'>Card Size:</span><span class='metric-value' id='card-size'>-</span></div>";
  html += "  <div class='metric'><span class='metric-label'>Total Space:</span><span class='metric-value' id='card-total'>-</span></div>";
  html += "  <div class='metric'><span class='metric-label'>Used Space:</span><span class='metric-value' id='card-used'>-</span></div>";
  html += "  <div class='metric'><span class='metric-label'>Free Space:</span><span class='metric-value' id='card-free'>-</span></div>";
  html += "</div>";
  // Format: also offered when the card is "Not Available" (a Raspberry Pi or exFAT card), that is when it helps
  html += "<p style='margin-top:14px;font-size:0.9em;color:var(--text-secondary);'>Format the card as FAT32 for the hotspot. <strong>Everything on the card is erased.</strong> After a format, download the DMR database again.</p>";
  html += "<button class='btn btn-danger' id='sd-format-btn' onclick='sdFormat()'>Format SD card</button>";
  html += "<div id='sd-format-status' style='margin-top:8px;font-size:0.9em;'></div>";
  html += "</div>";

  // Card 2: Owner Information
  html += "<div class='card'>";
  html += "<h3>Owner Information</h3>";
  html += "<p>Content of <code>owner.txt</code> file:</p>";
  html += "<pre id='owner-info'>Loading...</pre>";
  html += "<p>Write your callsign (from settings) to <code>owner.txt</code>:</p>";
  html += "<button class='btn btn-success' id='save-owner-btn' onclick='writeOwner()'>Write owner.txt</button>";
  html += "</div>";

  // Card 3: SD Card File Browser
  html += "<div class='card'>";
  html += "<h3>SD Card Browser</h3>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-bottom:10px;'>Browse, download and delete files on the SD card.</p>";
  // Path bar (row 1: label + path)
  html += "<div style='display:flex;align-items:center;gap:8px;background:rgba(0,0,0,0.15);border-radius:4px;padding:6px 10px 2px 10px;'>";
  html += "  <span style='color:var(--text-muted);font-size:0.85em;flex-shrink:0;'>Path:</span>";
  html += "  <span id='sd-browser-path' style='font-family:monospace;font-size:0.9em;flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;'>/</span>";
  html += "</div>";
  // Path bar (row 2: buttons)
  html += "<div style='display:flex;flex-wrap:wrap;align-items:center;gap:6px;margin-bottom:10px;padding:2px 10px 6px 10px;'>";
  html += "  <button id='sd-browser-up-btn' class='btn btn-secondary' onclick='sdBrsGoUp()' style='padding:3px 10px;font-size:0.85em;' disabled>&#8593; Up</button>";
  html += "  <button class='btn btn-primary' onclick='sdBrsRefresh()' style='padding:3px 10px;font-size:0.85em;'>&#8635; Refresh</button>";
  html += "  <button class='btn btn-success' onclick='sdBrsMkdirShow()' style='padding:3px 10px;font-size:0.85em;'>&#128193;+ Folder</button>";
  html += "  <button class='btn btn-primary' onclick='sdBrsUploadShow()' style='padding:3px 10px;font-size:0.85em;background:#1565c0;border-color:#1565c0;'>&#8679; Upload</button>";
  html += "</div>";
  // Mkdir input row (hidden by default)
  html += "<div id='sd-mkdir-row' style='display:none;align-items:center;gap:6px;margin-bottom:8px;'>";
  html += "  <input id='sd-mkdir-input' type='text' placeholder='New folder name' style='flex:1;padding:4px 8px;border-radius:4px;font-size:13px;' onkeydown='if(event.key==\"Enter\")sdBrsMkdir();'>";
  html += "  <button class='btn btn-success' onclick='sdBrsMkdir()' style='padding:3px 10px;font-size:0.85em;flex-shrink:0;'>Create</button>";
  html += "  <button class='btn btn-secondary' onclick='document.getElementById(\"sd-mkdir-row\").style.display=\"none\"' style='padding:3px 10px;font-size:0.85em;flex-shrink:0;'>Cancel</button>";
  html += "</div>";
  // Upload row (hidden by default)
  html += "<div id='sd-upload-row' style='display:none;align-items:center;gap:6px;margin-bottom:4px;'>";
  html += "  <input type='file' id='sd-upload-file' style='flex:1;font-size:12px;min-width:0;'>";
  html += "  <button class='btn btn-success' onclick='sdBrsUpload()' style='padding:3px 10px;font-size:0.85em;flex-shrink:0;'>Upload</button>";
  html += "  <button class='btn btn-secondary' onclick='sdBrsUploadHide()' style='padding:3px 10px;font-size:0.85em;flex-shrink:0;'>Cancel</button>";
  html += "</div>";
  html += "<div id='sd-upload-status' style='display:none;font-size:12px;margin-bottom:6px;padding:0 2px;'></div>";
  html += "<div style='overflow-x:auto;'>";
  html += "<table style='width:100%;border-collapse:collapse;font-size:13px;'>";
  html += "<thead><tr style='border-bottom:2px solid #444;color:var(--text-muted);'>";
  html += "  <th style='text-align:left;padding:6px;'>Name</th>";
  html += "  <th style='text-align:left;padding:6px;'>Size</th>";
  html += "  <th style='text-align:right;padding:6px;'>Actions</th>";
  html += "</tr></thead>";
  html += "<tbody id='sd-browser-body'>";
  html += "  <tr><td colspan='3' style='color:var(--text-muted);padding:8px;text-align:center;'>Loading...</td></tr>";
  html += "</tbody>";
  html += "</table>";
  html += "</div>";
  html += "</div>"; // close SD browser card

  html += "</div>"; // Close admin-grid

  html += "<script>";

  // Styled modal helpers (matching system_wifi / system_admin)
  html += "window.showModal = function(contentFn) {";
  html += "  var overlay = document.createElement('div');";
  html += "  overlay.className = 'modal-overlay';";
  html += "  var box = document.createElement('div');";
  html += "  box.className = 'modal-box';";
  html += "  contentFn(box, function() { document.body.removeChild(overlay); });";
  html += "  overlay.appendChild(box);";
  html += "  overlay.addEventListener('click', function(e) { if (e.target === overlay) document.body.removeChild(overlay); });";
  html += "  document.body.appendChild(overlay);";
  html += "  return overlay;";
  html += "};";
  html += "window.showAlert = function(msg) {";
  html += "  showModal(function(box, close) {";
  html += "    box.innerHTML = '<h4>' + msg + '</h4>';";
  html += "    var btns = document.createElement('div');";
  html += "    btns.className = 'modal-buttons';";
  html += "    var ok = document.createElement('button');";
  html += "    ok.textContent = 'OK';";
  html += "    ok.className = 'btn btn-primary';";
  html += "    ok.onclick = close;";
  html += "    btns.appendChild(ok);";
  html += "    box.appendChild(btns);";
  html += "  });";
  html += "};";
  html += "window.showConfirm = function(msg, onYes) {";
  html += "  showModal(function(box, close) {";
  html += "    box.innerHTML = '<h4>' + msg + '</h4>';";
  html += "    var btns = document.createElement('div');";
  html += "    btns.className = 'modal-buttons';";
  html += "    var yes = document.createElement('button');";
  html += "    yes.textContent = 'Yes';";
  html += "    yes.className = 'btn btn-success';";
  html += "    yes.onclick = function() { close(); onYes(); };";
  html += "    var no = document.createElement('button');";
  html += "    no.textContent = 'Cancel';";
  html += "    no.className = 'btn btn-danger';";
  html += "    no.onclick = close;";
  html += "    btns.appendChild(yes);";
  html += "    btns.appendChild(no);";
  html += "    box.appendChild(btns);";
  html += "  });";
  html += "};";

  html += "window.onload = function() {";
  html += "  checkSDCardStatus();";
  html += "  sdBrsNavigate('/');";
  html += "};";

  // Check SD card availability
  html += "function checkSDCardStatus() {";
  html += "  fetch('/api/sdcard/status').then(r=>r.json()).then(data=>{";
  html += "    const statusEl = document.getElementById('card-status');";
  html += "    if(data.available) {";
  html += "      statusEl.textContent = 'Available';";
  html += "      statusEl.style.color = 'var(--ok-color)';";
  html += "      if(data.type) document.getElementById('card-type').textContent = data.type;";
  html += "      if(data.sizeGB) document.getElementById('card-size').textContent = data.sizeGB.toFixed(2) + ' MB';";
  html += "      if(data.totalGB) document.getElementById('card-total').textContent = data.totalGB.toFixed(2) + ' MB';";
  html += "      if(data.usedGB) document.getElementById('card-used').textContent = data.usedGB.toFixed(2) + ' MB';";
  html += "      if(data.freeGB) document.getElementById('card-free').textContent = data.freeGB.toFixed(2) + ' MB';";
  html += "      refreshFileList();";
  html += "      loadOwnerInfo();";
  html += "    } else {";
  html += "      statusEl.textContent = 'Not Available';";
  html += "      statusEl.style.color = 'var(--bad-color)';";
  html += "    }";
  html += "  }).catch(e=>{";
  html += "    const statusEl = document.getElementById('card-status');";
  html += "    statusEl.textContent = 'Error checking status';";
  html += "    statusEl.style.color = 'var(--bad-color)';";
  html += "  });";
  html += "}";

  // Format the SD card: typed confirmation, then follow the SD card task until it is done
  html += "function sdFormat() {";
  html += "  uiPrompt('Format the SD card as FAT32?\\n\\nEVERYTHING on the card will be erased (database, logos, files).\\n\\nType FORMAT to continue:', sdFormatGo);";
  html += "}";
  html += "function sdFormatGo(t) {";
  html += "  if (t.trim().toUpperCase() !== 'FORMAT') { showAlert('Not formatted: type FORMAT to confirm'); return; }";
  html += "  var btn = document.getElementById('sd-format-btn'), st = document.getElementById('sd-format-status');";
  html += "  btn.disabled = true; st.style.color = ''; st.textContent = 'Starting...';";
  html += "  var fd = new FormData(); fd.append('confirm', 'FORMAT');";
  html += "  fetch('/api/sdcard/format', { method: 'POST', body: fd }).then(r=>r.json()).then(d=>{";
  html += "    if (!d.success) { st.textContent = d.message; st.style.color = 'var(--bad-color)'; btn.disabled = false; return; }";
  html += "    var started = Date.now();";
  html += "    (function poll() {";
  html += "      fetch('/api/sdcard/format/status').then(r=>r.json()).then(s=>{";
  html += "        if (s.state === 'running') {";
  html += "          st.textContent = s.message + ' ' + Math.round((Date.now() - started) / 1000) + ' s (a large card can take a minute)';";
  html += "          setTimeout(poll, 1500); return;";
  html += "        }";
  html += "        st.textContent = s.message; st.style.color = s.state === 'done' ? 'var(--ok-color)' : 'var(--bad-color)';";
  html += "        btn.disabled = false;";
  html += "        if (s.state === 'done') { showAlert(s.message); checkSDCardStatus(); sdBrsNavigate('/'); }";
  html += "      }).catch(()=>setTimeout(poll, 2000));";   // the hotspot may be slow to answer while writing
  html += "    })();";
  html += "  }).catch(e=>{ st.textContent = 'Error: ' + e.message; st.style.color = 'var(--bad-color)'; btn.disabled = false; });";
  html += "}";

  // Refresh file list — delegates to the browser card
  html += "function refreshFileList() { sdBrsRefresh(); }";

  // Load owner info
  html += "function loadOwnerInfo() {";
  html += "  fetch('/api/sdcard/owner').then(r=>r.text()).then(data=>{";
  html += "    document.getElementById('owner-info').textContent = data;";
  html += "  }).catch(e=>{ document.getElementById('owner-info').textContent = 'Could not read owner.txt'; });";
  html += "}";

  // Write owner.txt using saved callsign
  html += "function writeOwner() {";
  html += "  var btn = document.getElementById('save-owner-btn');";
  html += "  btn.disabled = true;";
  html += "  fetch('/api/sdcard/writeowner', { method: 'POST' }).then(r=>r.json()).then(data=>{";
  html += "    if (data && data.success) { showAlert('owner.txt written'); } else { showAlert('Error: ' + (data ? data.message : 'Unknown')); }";
  html += "    loadOwnerInfo(); refreshFileList(); btn.disabled = false;";
  html += "  }).catch(e=>{ showAlert('Error writing owner.txt: ' + e.message); btn.disabled = false; });";
  html += "}";

  // SD card browser JS
  html += "function sdBrsFormatSize(b) {";
  html += "  if (b >= 1048576) return (b/1048576).toFixed(1) + ' MB';";
  html += "  if (b >= 1024) return (b/1024).toFixed(1) + ' KB';";
  html += "  return b + ' B';";
  html += "}";
  html += "function sdBrsParentPath(p) {";
  html += "  if (p === '/') return '/';";
  html += "  var t = p.endsWith('/') ? p.slice(0,-1) : p;";
  html += "  var i = t.lastIndexOf('/');";
  html += "  return i <= 0 ? '/' : t.substring(0, i);";
  html += "}";
  html += "var sdBrsCurrentPath = '/';";
  html += "function sdBrsRefresh() { sdBrsNavigate(sdBrsCurrentPath); }";
  html += "function sdBrsGoUp() { sdBrsNavigate(sdBrsParentPath(sdBrsCurrentPath)); }";
  html += "function sdBrsNavThis(el) { sdBrsNavigate(el.dataset.path); }";
  html += "function sdBrsDelThis(el) { sdBrsDeleteFile(el.dataset.path); }";
  html += "function sdBrsNavigate(path) {";
  html += "  sdBrsCurrentPath = path;";
  html += "  document.getElementById('sd-browser-path').textContent = path;";
  html += "  document.getElementById('sd-browser-up-btn').disabled = (path === '/');";
  html += "  var tbody = document.getElementById('sd-browser-body');";
  html += "  tbody.innerHTML = '<tr><td colspan=\"3\" style=\"color:var(--text-muted);padding:8px;text-align:center\">Loading...</td></tr>';";
  html += "  fetch('/api/sdcard/ls?path=' + encodeURIComponent(path))";
  html += "    .then(function(r) { return r.json(); })";
  html += "    .then(function(data) {";
  html += "      if (data.mounted === false) {";
  html += "        tbody.innerHTML = '<tr><td colspan=\"3\" style=\"color:var(--bad-color);padding:8px;text-align:center\">SD card not mounted</td></tr>';";
  html += "        return;";
  html += "      }";
  html += "      var entries = data.entries || [];";
  html += "      entries.sort(function(a,b) { if(a.isDir!==b.isDir) return a.isDir?-1:1; return a.name.localeCompare(b.name); });";
  html += "      var rows = '';";
  html += "      entries.forEach(function(e) {";
  html += "        rows += '<tr style=\"border-bottom:1px solid #333\">';";
  html += "        if (e.isDir) {";
  html += "          rows += '<td style=\"padding:4px 6px;cursor:pointer;color:var(--link-color)\" data-path=\"' + e.path + '\" onclick=\"sdBrsNavThis(this)\">&#128193; ' + e.name + '/</td>';";
  html += "          rows += '<td style=\"padding:4px 6px;color:var(--text-muted);font-size:11px\">dir</td>';";
  html += "          rows += '<td style=\"padding:4px 2px;text-align:right\"><button class=\"btn btn-danger\" data-path=\"' + e.path + '\" style=\"padding:2px 8px;font-size:12px\" onclick=\"sdBrsDelThis(this)\">Del</button></td>';";
  html += "        } else {";
  html += "          rows += '<td style=\"padding:4px 6px\">&#128196; ' + e.name + '</td>';";
  html += "          rows += '<td style=\"padding:4px 6px;color:var(--text-muted);font-size:11px\">' + sdBrsFormatSize(e.size) + '</td>';";
  html += "          var isBootLogoSd = /^bootlogo.*\\.bin$/i.test(e.name);";
  html += "          rows += '<td style=\"padding:4px 2px;text-align:right;white-space:nowrap\">';";
  html += "          if (isBootLogoSd) rows += '<button class=\"btn btn-success\" data-path=\"' + e.path + '\" style=\"padding:2px 8px;font-size:12px;margin-right:4px\" onclick=\"sdBrsSetBoot(this)\">&#x1F5A5; Boot</button>';";
  html += "          rows += '<a href=\"/api/sdcard/browse/download?path=' + encodeURIComponent(e.path) + '\" download=\"' + e.name + '\" class=\"btn btn-secondary\" style=\"padding:2px 8px;font-size:12px;text-decoration:none;display:inline-block;margin-right:4px\">DL</a>';";
  html += "          rows += '<button class=\"btn btn-danger\" data-path=\"' + e.path + '\" style=\"padding:2px 8px;font-size:12px\" onclick=\"sdBrsDelThis(this)\">Del</button>';";
  html += "          rows += '</td>';";
  html += "        }";
  html += "        rows += '</tr>';";
  html += "      });";
  html += "      if (!rows) rows = '<tr><td colspan=\"3\" style=\"color:var(--text-muted);padding:8px;text-align:center\">Empty directory</td></tr>';";
  html += "      tbody.innerHTML = rows;";
  html += "    })";
  html += "    .catch(function() { tbody.innerHTML = '<tr><td colspan=\"3\" style=\"color:var(--bad-color);padding:8px\">Error loading directory</td></tr>'; });";
  html += "}";
  html += "function sdBrsDeleteFile(path) {";
  html += "  showConfirm('Delete: ' + path + '?', function() {";
  html += "    fetch('/api/sdcard/browse/delete?path=' + encodeURIComponent(path), {method:'POST'})";
  html += "      .then(function(r) { return r.text(); })";
  html += "      .then(function(msg) { showAlert(msg); sdBrsRefresh(); })";
  html += "      .catch(function() { showAlert('Error deleting file'); });";
  html += "  });";
  html += "}";
  html += "function doSetBootlogo(apiUrl, label) {";
  html += "  showConfirm('Set \"' + label + '\" as boot logo?\\nThis overwrites /bootlogo.bin on flash.', function() {";
  html += "    fetch(apiUrl, {method:'POST'})";
  html += "      .then(function(r) { return r.text(); })";
  html += "      .then(function(msg) {";
  html += "        showConfirm(msg + '\\n\\nReboot now to apply the new boot logo?', function() {";
  html += "          fetch('/api/reboot', {method:'POST'});";
  html += "        });";
  html += "      })";
  html += "      .catch(function() { showAlert('Error setting boot logo'); });";
  html += "  });";
  html += "}";
  html += "function sdBrsSetBoot(el) {";
  html += "  doSetBootlogo('/api/sdcard/set-bootlogo?path=' + encodeURIComponent(el.dataset.path), el.dataset.path);";
  html += "}";
  html += "function sdBrsMkdirShow() {";
  html += "  var row = document.getElementById('sd-mkdir-row');";
  html += "  if (row.style.display === 'none' || row.style.display === '') {";
  html += "    document.getElementById('sd-upload-row').style.display = 'none';";
  html += "    document.getElementById('sd-upload-status').style.display = 'none';";
  html += "    row.style.display = 'flex';";
  html += "    document.getElementById('sd-mkdir-input').value = '';";
  html += "    document.getElementById('sd-mkdir-input').focus();";
  html += "  } else { row.style.display = 'none'; }";
  html += "}";
  html += "function sdBrsUploadShow() {";
  html += "  var row = document.getElementById('sd-upload-row');";
  html += "  if (row.style.display === 'none' || !row.style.display) {";
  html += "    document.getElementById('sd-mkdir-row').style.display = 'none';";
  html += "    row.style.display = 'flex';";
  html += "    document.getElementById('sd-upload-file').value = '';";
  html += "    document.getElementById('sd-upload-status').style.display = 'none';";
  html += "  } else { row.style.display = 'none'; }";
  html += "}";
  html += "function sdBrsUploadHide() {";
  html += "  document.getElementById('sd-upload-row').style.display = 'none';";
  html += "  document.getElementById('sd-upload-status').style.display = 'none';";
  html += "}";
  html += "function sdBrsUpload() {";
  html += "  var fi = document.getElementById('sd-upload-file');";
  html += "  if (!fi.files.length) { showAlert('Please select a file'); return; }";
  html += "  var file = fi.files[0];";
  html += "  var fd = new FormData(); fd.append('file', file, file.name);";
  html += "  var st = document.getElementById('sd-upload-status');";
  html += "  st.style.display = 'block'; st.style.color = 'var(--text-muted)'; st.textContent = 'Uploading...';";
  html += "  var xhr = new XMLHttpRequest();";
  html += "  xhr.upload.onprogress = function(e) { if (e.lengthComputable) st.textContent = 'Uploading ' + Math.round(e.loaded*100/e.total) + '%'; };";
  html += "  xhr.onload = function() {";
  html += "    var ok = xhr.status === 200;";
  html += "    st.style.color = ok ? 'var(--ok-color)' : 'var(--bad-color)'; st.textContent = xhr.responseText;";
  html += "    if (ok) { fi.value = ''; document.getElementById('sd-upload-row').style.display = 'none'; sdBrsRefresh(); }";
  html += "  };";
  html += "  xhr.onerror = function() { st.style.color = 'var(--bad-color)'; st.textContent = 'Network error'; };";
  html += "  xhr.open('POST', '/api/sdcard/upload?path=' + encodeURIComponent(sdBrsCurrentPath));";
  html += "  xhr.send(fd);";
  html += "}";
  html += "function sdBrsMkdir() {";
  html += "  var name = document.getElementById('sd-mkdir-input').value.trim();";
  html += "  if (!name) return;";
  html += "  var path = (sdBrsCurrentPath === '/' ? '/' : sdBrsCurrentPath + '/') + name;";
  html += "  fetch('/api/sdcard/browse/mkdir?path=' + encodeURIComponent(path), {method:'POST'})";
  html += "    .then(function(r) { return r.text(); })";
  html += "    .then(function(msg) {";
  html += "      showAlert(msg);";
  html += "      document.getElementById('sd-mkdir-row').style.display = 'none';";
  html += "      sdBrsRefresh();";
  html += "    })";
  html += "    .catch(function() { showAlert('Error creating directory'); });";
  html += "}";

  html += "</script>";

  html += getFooter();
  html += "</div>"; // Close container
  html += "</body></html>";

  return html;
}

#endif // WEB_SYSTEM_SDCARD_H
