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
 * live.h - Live View page: the TFT caller screen (world map, great-circle arc, caller panel),
 * redrawn in the browser from the same data (/api/dmr-activity) instead of mirroring pixels —
 * so it looks sharp at any size and also works on OLED-only boards, which have no map today.
 * Layout mirrors drawCallView() in src/display/tft_display.cpp.
 *
 * The world map is one SVG path per country (WORLDMAP_SVG_COUNTRIES, ISO alpha-2 -> path):
 * drawing them all together is both the land fill and the borders (a shared edge between two
 * countries reads as a line), and the caller's own country can be redrawn on top, highlighted,
 * while a call is in progress. The country-bounding-box zoom extension (so a large/split country
 * like Alaska or Russia isn't cut off when zoomed) is the same idea too. Technique from
 * fernandofatech's Community Edition fork (github.com/fernandofatech/esp32-mmdvm-hotspot-ce),
 * independently built for his own /live page - credited here with thanks.
 */

#ifndef WEB_LIVE_H
#define WEB_LIVE_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/web/include/country_codes.h"
#include "src/web/include/worldmap_svg.h"
#include "src/web/include/live_js.h"

String getLivePageHTML()
{
  extern String userCallsign;
  HtmlOut html;
  html.reserve(14000);
  html = "<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1.0'><title>Live View - " + userCallsign + "</title>";
  html += getSharedStyles();

  html += "<style>";
  html += "body{overflow-x:hidden}";
  html += ".live-wrap{display:flex;flex-direction:column;gap:12px;padding:24px 3vw 12px;width:100%;box-sizing:border-box}";
  html += ".live-topbar{display:flex;align-items:center;justify-content:space-between;background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:8px;padding:10px 16px}";
  html += ".live-call{font-size:1.4em;font-weight:bold;letter-spacing:2px;color:var(--text-primary)}";
  html += "#live-badge{font-size:1em;padding:6px 18px;border-radius:14px;color:#fff;background:#555;font-weight:bold}";
  html += ".live-body{display:flex;gap:12px;flex-wrap:wrap;min-height:64vh}";
  html += ".live-map-card{display:flex;flex-direction:column;flex:3 1 480px;background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:8px;padding:10px;min-width:280px}";
  html += "#live-map{flex:1;min-height:0;width:100%;display:block;background:#0b1620;border-radius:4px}";
  // Light theme: a light map (light blue sea, off-white land, thin dark borders) instead of the dark one.
  // CSS beats the SVG's own fill/stroke attributes, so the theme button switches it at once. Orange
  // (caller) and green (own position, RF) stay; the travelling packet dot is dark here, white would vanish.
  html += ":root:not([data-theme='dark']) #live-map{background:#d6e6f0}";
  html += ":root:not([data-theme='dark']) #live-land{fill:#f5f2ea;stroke:rgba(40,55,70,0.5)}";
  html += ":root:not([data-theme='dark']) #live-pkt[data-live='1']{fill:#2c3e50}";
  html += ":root:not([data-theme='dark']) #live-pkt[data-live='0']{fill:#8a6a3a}";
  html += ".live-fs-btn{background:var(--bg-secondary);border:1px solid var(--border-color);color:var(--text-primary);border-radius:6px;padding:4px 10px;cursor:pointer}";
  // Right sidebar: recent-callers feed (narrow column, so a stacked list reads better than a table)
  html += ".live-sidebar{display:flex;flex-direction:column;flex:1 1 260px;background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:8px;padding:12px 16px;min-width:220px;overflow-y:auto}";
  html += ".live-sidebar h3{margin:0 0 8px 0;font-size:0.8em;letter-spacing:1px;text-transform:uppercase;color:var(--text-secondary)}";
  html += ".live-hist-row{padding:7px 0;border-top:1px solid var(--border-color)}";
  html += ".live-hist-row:first-child{border-top:none}";
  html += ".live-hist-time{color:var(--text-secondary);font-size:0.8em;float:right}";
  html += ".live-hist-call{font-weight:bold}";
  html += ".live-hist-sub{color:var(--text-secondary);font-size:0.85em;margin-top:2px}";
  // Full-width strip under the map: the single current/last-heard caller, spread across the width
  html += ".live-caller-card{display:flex;align-items:center;gap:22px;flex-wrap:wrap;background:var(--bg-secondary);border:1px solid var(--border-color);border-radius:8px;padding:14px 20px}";
  html += "#live-panel-flag{font-size:2.4em;line-height:1}";
  html += "#live-panel-call{font-size:1.6em;font-weight:bold;color:var(--text-primary)}";
  html += "#live-panel-sub{color:var(--text-secondary);margin-top:4px;line-height:1.4}";
  // Right side of the caller card: talkgroup/timeslot (or reflector) above the timer / last heard
  html += ".live-panel-right{margin-left:auto;text-align:right}";
  html += "#live-panel-route{color:var(--text-secondary);margin-bottom:4px}";
  html += "#live-panel-bottom{font-size:1.2em;font-weight:bold}";
  html += "#live-hose{display:inline-block;margin-top:6px;font-size:0.85em;color:var(--text-secondary);text-decoration:none}";
  html += "#live-hose:hover{color:var(--text-primary);text-decoration:underline}";
  // Fullscreen: hide the nav bar (requestFullscreen() targets <html>, so its descendants match
  // :fullscreen) but keep the footer/copyright — body itself becomes the 100vh flex column (topbar,
  // map, caller-card, footer), with live-wrap+live-body as the flexible remainder, so everything
  // (footer included) always fits in the viewport with no scrolling, however tall the other pieces
  // happen to render.
  html += ":fullscreen .navbar,:-webkit-full-screen .navbar{display:none}";
  // body{padding-top:50px} (shared styles.h) reserves space for the fixed navbar — still applies
  // even though the navbar itself is hidden above, so it must be cleared here too or fullscreen
  // ends up 50px taller than the viewport and scrolls
  html += ":fullscreen body,:-webkit-full-screen body{padding-top:0;height:100vh;display:flex;flex-direction:column;overflow:hidden}";
  html += ":fullscreen .live-wrap,:-webkit-full-screen .live-wrap{flex:1;min-height:0;overflow:hidden}";
  html += ":fullscreen .live-body,:-webkit-full-screen .live-body{flex:1;min-height:0}";
  html += "</style>";
  html += "</head><body>";

  html += getNavigation("live");

  html += "<div class='live-wrap'>";
  html += "<div class='live-topbar'>";
  html += "<span class='live-call'>" + userCallsign + "</span>";
  html += "<span id='live-badge'>LISTENING</span>";
  html += "<button id='live-fs-btn' class='live-fs-btn' onclick='liveFullscreen()'>&#x26F6; Fullscreen</button>";
  html += "</div>";

  html += "<div class='live-body'>";
  html += "<div class='live-map-card'>";
  html += "<svg id='live-map' viewBox='" + String(WORLDMAP_SVG_VIEWBOX) + "' preserveAspectRatio='xMidYMid meet'>";
  html += "<path id='live-land' fill='#2d4b5a' fill-rule='evenodd' stroke='rgba(255,255,255,0.35)' stroke-width='0.7' vector-effect='non-scaling-stroke'/>";
  html += "<path id='live-hl' fill-rule='evenodd' stroke-width='1.4' vector-effect='non-scaling-stroke' style='opacity:0;transition:opacity 0.8s'/>";
  // Up to 3 persistent segments (a dateline-crossing arc needs more than one) - kept as the same
  // elements across polls (only their 'd' is updated, never recreated), so the traveling "packet"
  // dot's <mpath> below can keep following segment 0 without losing its reference each poll tick.
  html += "<g id='live-arc'>";
  html += "<path id='live-arc-0'/><path id='live-arc-1'/><path id='live-arc-2'/>";
  html += "</g>";
  html += "<circle id='live-pkt' r='0' fill='#fff'>";
  html += "<animateMotion id='live-pkt-motion' dur='1.8s' repeatCount='indefinite' rotate='auto'><mpath href='#live-arc-0'/></animateMotion>";
  html += "</circle>";
  html += "<circle id='live-own-dot' r='1.8' fill='#2ecc71' visibility='hidden'></circle>";
  html += "<circle id='live-caller-pulse' r='3' fill='none' stroke='#e67e22' stroke-width='0.6' visibility='hidden'></circle>";
  html += "<circle id='live-caller-dot' r='1.8' fill='#e67e22' visibility='hidden'></circle>";
  html += "</svg>";
  html += "</div>";

  html += "<div class='live-sidebar'>";
  html += "<h3>Recent Callers</h3>";
  html += "<div id='live-history-list'><div style='color:var(--text-secondary);padding:6px 0;'>No calls yet</div></div>";
  html += "</div>"; // live-sidebar
  html += "</div>"; // live-body

  html += "<div class='live-caller-card'>";
  html += "<div id='live-panel-flag'></div>";
  html += "<div>";
  html += "<div id='live-panel-call'>LISTENING</div>";
  html += "<div id='live-panel-sub'>Waiting for the first call</div>";
  html += "</div>";
  html += "<div class='live-panel-right'><div id='live-panel-route'></div><div id='live-panel-bottom'></div>"
          "<a id='live-hose' target='_blank' rel='noopener' style='display:none'></a></div>";
  html += "</div>"; // live-caller-card
  html += "</div>"; // live-wrap

  html += getFooter();

  // Map and script are separate files the browser keeps in its cache (see live_js.h and
  // worldmap_svg.h); only the small country-name table stays inline, it is shared with Home.
  html += "<script src='/js/worldmap.js?v=" WORLDMAP_JS_HASH "'></script>";
  html += "<script>";
  html += getCountryFlagJS();
  html += "</script>";
  html += "<script src='/js/live.js?v=" + liveJsHash() + "'></script>";

  html += "</body></html>";
  return html;
}

#endif // WEB_LIVE_H
