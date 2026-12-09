// CS2 DMA Radar - In-Game Steam Overlay & CS2 Native Icons Enhancement

(function () {
  console.log("[HUD Enhancement] Initializing CS2 Native Game Icons...");

  // 1. CS2 官方精確校準邊界 (保證坐標 100% 吻合)
  const MAP_PREVIEWS = {
    "de_dust2": { url: "/assets/de_dust2_radar.834c3cda.png", bounds: [[-127, -247], [323, 202]] },
    "de_inferno": { url: "/assets/de_inferno_radar.07455701.png", bounds: [[-112, -206], [380, 292]] },
    "de_mirage": { url: "/assets/de_mirage_radar.72b825fc.png", bounds: [[-340, -322], [172, 188]] },
    "de_nuke": { url: "/assets/de_nuke_radar.e648fa0e.png", bounds: [[-441, -329], [304, 357]] },
    "de_overpass": { url: "/assets/de_overpass_radar.0a4edcb1.png", bounds: [[-361, -479], [181, 42]] },
    "de_vertigo": { url: "/assets/de_vertigo_radar.e4e7818d.png", bounds: [[-223, -312], [172, 84]] },
    "de_train": { url: "/assets/de_train_radar.b708a737.png", bounds: [[-237, -244], [233, 206]] },
    "de_anubis": { url: "/assets/de_anubis_radar.a117c55f.png", bounds: [[-330, -315], [156, 185]] },
    "de_ancient": { url: "/assets/de_ancient_radar.0e7689cd.png", bounds: [[-295, -293], [217, 215]] }
  };
  window.MAP_PREVIEWS = MAP_PREVIEWS;

  // CS2 官方隊友五色色票
  const CS2_COLORS = {
    0: "#53a4db", // 0: Blue 藍色
    1: "#48a248", // 1: Green 綠色
    2: "#fed000", // 2: Yellow 黃色
    3: "#f6831d", // 3: Orange 橙色
    4: "#a44cb2"  // 4: Purple 紫色
  };
  window.CS2_COLORS = CS2_COLORS;

  const PREFS_KEY = "cs2_hud_prefs";
  const DEFAULT_PREFS = {
    circleMask: false,
    showHealthText: false,
    crosshair: false,
    mapOpacity: 1.0,
    iconScale: 1.0
  };

  function clamp(num, min, max, fallback) {
    if (typeof num !== "number" || !Number.isFinite(num)) return fallback;
    return Math.min(max, Math.max(min, num));
  }

  function loadPrefs() {
    try {
      const raw = localStorage.getItem(PREFS_KEY);
      if (!raw) return Object.assign({}, DEFAULT_PREFS);
      const parsed = JSON.parse(raw);
      return {
        circleMask: Boolean(parsed.circleMask),
        showHealthText: Boolean(parsed.showHealthText),
        crosshair: Boolean(parsed.crosshair),
        mapOpacity: clamp(Number(parsed.mapOpacity), 0.3, 1.0, DEFAULT_PREFS.mapOpacity),
        iconScale: clamp(Number(parsed.iconScale), 0.7, 1.6, DEFAULT_PREFS.iconScale)
      };
    } catch (e) {
      return Object.assign({}, DEFAULT_PREFS);
    }
  }

  function savePrefs(prefs) {
    try {
      localStorage.setItem(PREFS_KEY, JSON.stringify(prefs));
    } catch (e) {}
  }

  const prefs = loadPrefs();
  window.showHealthText = prefs.showHealthText;

  let lastLocalZ = null;

  function applyVisualVars(p) {
    const root = document.documentElement;
    if (!root) return;
    root.style.setProperty("--hud-map-opacity", String(p.mapOpacity));
    root.style.setProperty("--hud-icon-scale", String(p.iconScale));
  }
  applyVisualVars(prefs);

  // 非阻塞提示 Toast (避免 Steam Overlay 彈出 alert 搶走焦點)
  let toastTimer = null;
  function showToast(msg, durationMs) {
    let el = document.getElementById("hud-toast");
    if (!el && document.body) {
      el = document.createElement("div");
      el.id = "hud-toast";
      document.body.appendChild(el);
    }
    if (!el) return;
    el.textContent = msg;
    el.classList.add("show");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => {
      el.classList.remove("show");
    }, durationMs || 2000);
  }

  // 2. CS2 原版風格圖標生成引擎
  window.getCS2RadarIcon = function (s, latlng, rotateWithMap) {
    const angle = s.localPlayer ? (rotateWithMap ? s.angles : 0) : (s.angles || 0);
    const hasC4 = !!(s.hasC4 || s.carryingC4 || s.c4 || s.isC4Carrier);

    if (s.localPlayer && typeof s.z === "number" && Number.isFinite(s.z)) {
      lastLocalZ = s.z;
    }

    // ================= A. 敵人: CS2 經典紅色菱形 ◆ =================
    if (s.enemy) {
      let level = "same";
      if (s.sameLevel === false) {
        const zDiff = (typeof s.zDiff === "number" && Number.isFinite(s.zDiff))
          ? s.zDiff
          : (typeof s.z === "number" && Number.isFinite(s.z) && lastLocalZ !== null ? s.z - lastLocalZ : null);
        if (zDiff === null) level = "unknown";
        else level = zDiff > 0 ? "higher" : "lower";
      }

      let svgHtml = "";
      if (level === "higher") {
        // 敵人高於自身: 紅色菱形 + 頂部小三角
        svgHtml = `<svg width="18" height="18" viewBox="-9 -9 18 18" style="display:block; overflow:visible;">
          <rect x="-3.8" y="-2" width="7.6" height="7.6" rx="0.8" transform="rotate(45)" fill="#e51c23" stroke="#000000" stroke-width="1.0"/>
          <polygon points="0,-8 -3.2,-4 3.2,-4" fill="#e51c23" stroke="#000000" stroke-width="0.8"/>
          ${hasC4 ? `<rect x="-2.5" y="-1.5" width="5" height="3" rx="0.5" fill="#f59e0b" stroke="#000" stroke-width="0.6"/>` : ""}
        </svg>`;
      } else if (level === "lower") {
        // 敵人低於自身: 紅色菱形 + 底部小三角
        svgHtml = `<svg width="18" height="18" viewBox="-9 -9 18 18" style="display:block; overflow:visible;">
          <rect x="-3.8" y="-5.6" width="7.6" height="7.6" rx="0.8" transform="rotate(45)" fill="#e51c23" stroke="#000000" stroke-width="1.0"/>
          <polygon points="0,8 -3.2,4 3.2,4" fill="#e51c23" stroke="#000000" stroke-width="0.8"/>
          ${hasC4 ? `<rect x="-2.5" y="-1.5" width="5" height="3" rx="0.5" fill="#f59e0b" stroke="#000" stroke-width="0.6"/>` : ""}
        </svg>`;
      } else if (level === "unknown") {
        // 異層但未知高低方向: 紅色菱形 + 上下中性刻度
        svgHtml = `<svg width="18" height="18" viewBox="-9 -9 18 18" style="display:block; overflow:visible;">
          <rect x="-3.8" y="-3.8" width="7.6" height="7.6" rx="0.8" transform="rotate(45)" fill="#e51c23" stroke="#000000" stroke-width="1.0"/>
          <line x1="-2.2" y1="-7.2" x2="2.2" y2="-7.2" stroke="#fca5a5" stroke-width="1.2" stroke-linecap="round"/>
          <line x1="-2.2" y1="7.2" x2="2.2" y2="7.2" stroke="#fca5a5" stroke-width="1.2" stroke-linecap="round"/>
          ${hasC4 ? `<rect x="-2.5" y="-1.5" width="5" height="3" rx="0.5" fill="#f59e0b" stroke="#000" stroke-width="0.6"/>` : ""}
        </svg>`;
      } else {
        // 同層敵人: 標準 CS2 原版紅色菱形 ◆
        svgHtml = `<svg width="18" height="18" viewBox="-9 -9 18 18" style="display:block; overflow:visible;">
          <rect x="-3.8" y="-3.8" width="7.6" height="7.6" rx="0.8" transform="rotate(45)" fill="#e51c23" stroke="#000000" stroke-width="1.0"/>
          ${hasC4 ? `<rect x="-2.5" y="-1.5" width="5" height="3" rx="0.5" fill="#f59e0b" stroke="#000" stroke-width="0.6"/>` : ""}
        </svg>`;
      }

      const enemyIcon = L.divIcon({
        className: "cs2-radar-icon cs2-enemy-diamond",
        html: svgHtml,
        iconSize: [18, 18],
        iconAnchor: [9, 9]
      });

      const marker = L.marker(latlng, { icon: enemyIcon });

      if (window.showHealthText) {
        const healthIcon = L.divIcon({
          className: "health-marker",
          html: `<div class="health-text" style="color:#f87171;">${s.health}</div>`,
          iconSize: [24, 14],
          iconAnchor: [12, -6]
        });
        return [marker, L.marker(latlng, { icon: healthIcon })];
      }
      return marker;
    }

    // ================= B. 本地玩家 (自己) =================
    if (s.localPlayer) {
      const selfColor = (s.compTeammateColor !== undefined && CS2_COLORS[s.compTeammateColor]) ? CS2_COLORS[s.compTeammateColor] : "#53a4db";

      const localSvg = `<svg width="22" height="22" viewBox="-11 -11 22 22" style="display:block; overflow:visible;">
        <path d="M 0 0 L -10 -16 A 19 19 0 0 1 10 -16 Z" fill="rgba(255, 255, 255, 0.22)" stroke="none" />
        <polygon points="0,-9.5 -2.8,-4.2 2.8,-4.2" fill="#ffffff" stroke="#000000" stroke-width="0.9" stroke-linejoin="round"/>
        <circle cx="0" cy="0" r="3.8" fill="${selfColor}" stroke="#000000" stroke-width="1.1"/>
        ${hasC4 ? `<g transform="translate(4, -4)"><rect x="-2.5" y="-1.8" width="5" height="3.6" rx="0.6" fill="#f59e0b" stroke="#000" stroke-width="0.7"/><line x1="-0.8" y1="-1.8" x2="-0.8" y2="1.8" stroke="#000" stroke-width="0.5"/></g>` : ""}
      </svg>`;

      const localIcon = L.divIcon({
        className: "cs2-radar-icon cs2-localplayer-icon",
        html: localSvg,
        iconSize: [22, 22],
        iconAnchor: [11, 11]
      });

      const marker = L.marker(latlng, {
        icon: localIcon,
        rotationAngle: angle,
        rotationOrigin: "11px 11px"
      });

      if (window.showHealthText) {
        const healthIcon = L.divIcon({
          className: "health-marker",
          html: `<div class="health-text" style="color:${selfColor};">${s.health}</div>`,
          iconSize: [24, 14],
          iconAnchor: [12, -6]
        });
        return [marker, L.marker(latlng, { icon: healthIcon })];
      }
      return marker;
    }

    // ================= C. 隊友 =================
    const teammateColor = (s.compTeammateColor !== undefined && CS2_COLORS[s.compTeammateColor]) ? CS2_COLORS[s.compTeammateColor] : "#53a4db";

    const teammateSvg = `<svg width="22" height="22" viewBox="-11 -11 22 22" style="display:block; overflow:visible;">
      <polygon points="0,-9.5 -2.8,-4.2 2.8,-4.2" fill="#ffffff" stroke="#000000" stroke-width="0.9" stroke-linejoin="round"/>
      <circle cx="0" cy="0" r="3.8" fill="${teammateColor}" stroke="#000000" stroke-width="1.1"/>
      ${hasC4 ? `<g transform="translate(4, -4)"><rect x="-2.5" y="-1.8" width="5" height="3.6" rx="0.6" fill="#f59e0b" stroke="#000" stroke-width="0.7"/><line x1="-0.8" y1="-1.8" x2="-0.8" y2="1.8" stroke="#000" stroke-width="0.5"/></g>` : ""}
    </svg>`;

    const teammateIcon = L.divIcon({
      className: "cs2-radar-icon cs2-teammate-icon",
      html: teammateSvg,
      iconSize: [22, 22],
      iconAnchor: [11, 11]
    });

    const marker = L.marker(latlng, {
      icon: teammateIcon,
      rotationAngle: angle,
      rotationOrigin: "11px 11px"
    });

    if (window.showHealthText) {
      const healthIcon = L.divIcon({
        className: "health-marker",
        html: `<div class="health-text" style="color:${teammateColor};">${s.health}</div>`,
        iconSize: [24, 14],
        iconAnchor: [12, -6]
      });
      return [marker, L.marker(latlng, { icon: healthIcon })];
    }
    return marker;
  };

  // 手動清除已保存的地圖邊界緩存
  function resetCorruptBounds() {
    try {
      const keys = Object.keys(localStorage);
      keys.forEach((k) => {
        if (k.startsWith("bounds_")) {
          localStorage.removeItem(k);
        }
      });
    } catch (e) {}
  }

  let uiInitialized = false;
  let offlineOverlay = null;
  let offlineDemoLayer = null;
  let currentOfflineMap = "";
  let liveCheckTimer = null;
  let isCollapsed = true;
  let isCircleMask = prefs.circleMask;
  let isCrosshair = prefs.crosshair;

  // 全景居中適配
  function fitFullMap() {
    if (!window.radarMap) return;
    try {
      window.radarMap.invalidateSize();
      let targetBounds = null;

      window.radarMap.eachLayer((layer) => {
        if (layer.getBounds && layer._image) {
          targetBounds = layer.getBounds();
        }
      });

      if (targetBounds) {
        window.radarMap.fitBounds(targetBounds, {
          animate: false,
          padding: [5, 5]
        });
      }
    } catch (e) {}
  }
  window.fitFullMap = fitFullMap;

  function clearOfflinePreview() {
    if (window.radarMap) {
      if (offlineOverlay) window.radarMap.removeLayer(offlineOverlay);
      if (offlineDemoLayer) window.radarMap.removeLayer(offlineDemoLayer);
    }
    offlineOverlay = null;
    offlineDemoLayer = null;
    currentOfflineMap = "";
    if (liveCheckTimer) {
      clearInterval(liveCheckTimer);
      liveCheckTimer = null;
    }
  }

  function ensureLiveCheckTimer() {
    if (liveCheckTimer) return;
    liveCheckTimer = setInterval(() => {
      if (!offlineOverlay && !offlineDemoLayer) {
        clearInterval(liveCheckTimer);
        liveCheckTimer = null;
        return;
      }
      if (window.radarMap) {
        let hasGameMap = false;
        window.radarMap.eachLayer((l) => {
          if (l !== offlineOverlay && l !== offlineDemoLayer && l._image) hasGameMap = true;
        });
        if (hasGameMap) {
          clearOfflinePreview();
          const sel = document.getElementById("select-test-map");
          if (sel) sel.value = "";
          console.log("[HUD Enhancement] Live game detected, cleared demo layers.");
        }
      }
    }, 1000);
  }

  // 離線展示原版風格圖標 (方便未進遊戲時直接驗收效果)
  function renderDemoMarkers(mapKey) {
    if (!window.radarMap) return;
    if (offlineDemoLayer) {
      window.radarMap.removeLayer(offlineDemoLayer);
      offlineDemoLayer = null;
    }

    if (mapKey === "de_mirage") {
      const demoPlayers = [
        { x: -900, y: -950, z: 0, localPlayer: true, compTeammateColor: 0, angles: -45, health: 100 },
        { x: -1600, y: -400, z: 0, compTeammateColor: 2, angles: 20, health: 100, hasC4: true },
        { x: -800, y: 700, z: 0, compTeammateColor: 3, angles: -90, health: 85 },
        { x: -850, y: 850, z: 0, compTeammateColor: 4, angles: -110, health: 90 },
        { x: -1100, y: 750, z: 0, compTeammateColor: 1, angles: -60, health: 100 },
        { x: -1550, y: -900, z: 0, enemy: true, sameLevel: true, health: 100 },
        { x: -1300, y: -500, z: 300, enemy: true, sameLevel: false, zDiff: 300, health: 100 },
        { x: -1050, y: -250, z: -280, enemy: true, sameLevel: false, zDiff: -280, health: 72 }
      ];

      const markers = [];
      demoPlayers.forEach((p) => {
        const latlng = L.latLng(p.x / 10, p.y / 10);
        const m = window.getCS2RadarIcon(p, latlng, false);
        if (Array.isArray(m)) markers.push(...m);
        else if (m) markers.push(m);
      });
      offlineDemoLayer = L.layerGroup(markers).addTo(window.radarMap);
    }
  }

  function initUI() {
    if (uiInitialized) return;
    if (document.body) {
      document.body.classList.add("hud-mode");
    }
    const controlPanel = document.querySelector(".control");
    if (!controlPanel) {
      setTimeout(initUI, 200);
      return;
    }
    uiInitialized = true;

    controlPanel.classList.add("panel-collapsed");
    document.body.classList.toggle("radar-circle-mask", isCircleMask);
    document.body.classList.toggle("radar-crosshair", isCrosshair);

    if (!document.getElementById("hud-circle-mask-overlay")) {
      const circleOverlay = document.createElement("div");
      circleOverlay.id = "hud-circle-mask-overlay";
      document.body.appendChild(circleOverlay);
    }
    if (!document.getElementById("hud-crosshair-overlay")) {
      const crosshairOverlay = document.createElement("div");
      crosshairOverlay.id = "hud-crosshair-overlay";
      document.body.appendChild(crosshairOverlay);
    }

    // 左上角懸浮按鈕: [☰ 選單 (M)]
    let leftFab = document.getElementById("hud-left-fab");
    if (!leftFab) {
      leftFab = document.createElement("button");
      leftFab.id = "hud-left-fab";
      leftFab.className = "hud-mini-fab";
      leftFab.innerHTML = "☰ 選單 (M)";
      leftFab.title = "點擊或按 [M] 鍵展開/收起控制面板";
      document.body.appendChild(leftFab);
    }

    function toggleControlPanel() {
      isCollapsed = !isCollapsed;
      controlPanel.classList.toggle("panel-collapsed", isCollapsed);
      leftFab.innerHTML = isCollapsed ? "☰ 選單 (M)" : "◀ 收起 (M)";
      setTimeout(fitFullMap, 260);
    }
    leftFab.addEventListener("click", toggleControlPanel);

    // 右上角極簡齒輪按鈕: [⚙ 設定]
    if (!document.getElementById("hud-gear-fab")) {
      const gearFab = document.createElement("button");
      gearFab.id = "hud-gear-fab";
      gearFab.className = "hud-mini-fab";
      gearFab.innerHTML = "⚙ 設定";
      gearFab.title = "開啟/關閉快捷調整選單";
      document.body.appendChild(gearFab);

      const popup = document.createElement("div");
      popup.id = "hud-settings-popup";
      popup.innerHTML = `
        <div class="hud-popup-title">局內 HUD 快速設定</div>
        <button id="btn-fit-map" class="hud-action-btn">🎯 全局全景自適應</button>
        <button id="btn-circle-mask" class="hud-action-btn">⭕ 圓形 / 方形雷達</button>
        <button id="btn-toggle-hp" class="hud-action-btn"></button>
        <button id="btn-crosshair" class="hud-action-btn"></button>
        <div class="hud-slider-row">
          <div class="hud-slider-head"><span>🗺️ 地圖透明度</span><span id="val-map-opacity"></span></div>
          <input id="rng-map-opacity" class="hud-slider" type="range" min="0.3" max="1.0" step="0.05">
        </div>
        <div class="hud-slider-row">
          <div class="hud-slider-head"><span>🔎 圖標縮放</span><span id="val-icon-scale"></span></div>
          <input id="rng-icon-scale" class="hud-slider" type="range" min="0.7" max="1.6" step="0.05">
        </div>
        <button id="btn-reset-cache" class="hud-action-btn" style="color:#f87171;">🧹 校準重設坐標 (清除緩存)</button>
        <div style="margin-top:2px;">
          <select id="select-test-map" class="hud-action-btn" style="text-align:left;">
            <option value="">🗺️ 離線測試地圖...</option>
            <option value="de_mirage">Mirage (荒漠迷城 - 原版標記展示)</option>
            <option value="de_dust2">Dust II (沙二)</option>
            <option value="de_inferno">Inferno (煉獄小鎮)</option>
            <option value="de_nuke">Nuke (核子危機)</option>
            <option value="de_overpass">Overpass (死亡遊樂園)</option>
            <option value="de_vertigo">Vertigo (殞命大廈)</option>
            <option value="de_train">Train (列車停放站)</option>
            <option value="de_ancient">Ancient (遠古遺跡)</option>
            <option value="de_anubis">Anubis (阿努比斯)</option>
            <option value="__clear__">❌ 清除離線預覽</option>
          </select>
        </div>
        <div class="hud-popup-hint">[M] 選單開關 · [H] 純淨雷達<br>雙擊地圖一鍵居中全局</div>
      `;
      document.body.appendChild(popup);

      const btnCircle = document.getElementById("btn-circle-mask");
      const btnHp = document.getElementById("btn-toggle-hp");
      const btnCross = document.getElementById("btn-crosshair");
      const rngOpacity = document.getElementById("rng-map-opacity");
      const valOpacity = document.getElementById("val-map-opacity");
      const rngScale = document.getElementById("rng-icon-scale");
      const valScale = document.getElementById("val-icon-scale");

      function syncControlsUI() {
        btnCircle.classList.toggle("active", isCircleMask);
        btnHp.innerText = window.showHealthText ? "❤️ 血量文字: 開" : "❤️ 血量文字: 關 (原版)";
        btnHp.classList.toggle("active", window.showHealthText);
        btnCross.classList.toggle("active", isCrosshair);
        btnCross.innerText = isCrosshair ? "➕ 準星線 (開)" : "➕ 準星線 (關)";
        rngOpacity.value = String(prefs.mapOpacity);
        valOpacity.textContent = Math.round(prefs.mapOpacity * 100) + "%";
        rngScale.value = String(prefs.iconScale);
        valScale.textContent = prefs.iconScale.toFixed(2) + "x";
      }
      syncControlsUI();

      gearFab.addEventListener("click", (e) => {
        e.stopPropagation();
        popup.classList.toggle("show");
      });

      document.addEventListener("click", (e) => {
        if (!popup.contains(e.target) && e.target !== gearFab) {
          popup.classList.remove("show");
        }
      });

      document.getElementById("btn-fit-map").addEventListener("click", () => {
        fitFullMap();
        popup.classList.remove("show");
      });

      btnCircle.addEventListener("click", () => {
        isCircleMask = !isCircleMask;
        prefs.circleMask = isCircleMask;
        document.body.classList.toggle("radar-circle-mask", isCircleMask);
        savePrefs(prefs);
        syncControlsUI();
        setTimeout(fitFullMap, 50);
      });

      btnHp.addEventListener("click", () => {
        window.showHealthText = !window.showHealthText;
        prefs.showHealthText = window.showHealthText;
        savePrefs(prefs);
        syncControlsUI();
        if (currentOfflineMap) renderDemoMarkers(currentOfflineMap);
      });

      btnCross.addEventListener("click", () => {
        isCrosshair = !isCrosshair;
        prefs.crosshair = isCrosshair;
        document.body.classList.toggle("radar-crosshair", isCrosshair);
        savePrefs(prefs);
        syncControlsUI();
      });

      rngOpacity.addEventListener("input", () => {
        prefs.mapOpacity = clamp(parseFloat(rngOpacity.value), 0.3, 1.0, 1.0);
        applyVisualVars(prefs);
        valOpacity.textContent = Math.round(prefs.mapOpacity * 100) + "%";
        savePrefs(prefs);
      });

      rngScale.addEventListener("input", () => {
        prefs.iconScale = clamp(parseFloat(rngScale.value), 0.7, 1.6, 1.0);
        applyVisualVars(prefs);
        valScale.textContent = prefs.iconScale.toFixed(2) + "x";
        savePrefs(prefs);
      });

      document.getElementById("btn-reset-cache").addEventListener("click", () => {
        resetCorruptBounds();
        const origResetBtn = document.querySelector(".reset-btn");
        if (origResetBtn) origResetBtn.click();
        showToast("已重設所有地圖邊界緩存");
        popup.classList.remove("show");
        setTimeout(fitFullMap, 100);
      });

      const selMap = document.getElementById("select-test-map");
      selMap.addEventListener("change", (e) => {
        const mapKey = e.target.value;
        if (mapKey === "__clear__") {
          clearOfflinePreview();
          selMap.value = "";
          showToast("已清除離線預覽圖層");
          popup.classList.remove("show");
          return;
        }
        if (mapKey && MAP_PREVIEWS[mapKey] && window.radarMap) {
          clearOfflinePreview();
          currentOfflineMap = mapKey;
          const mapData = MAP_PREVIEWS[mapKey];
          offlineOverlay = L.imageOverlay(mapData.url, mapData.bounds, { opacity: 1, interactive: true });
          offlineOverlay.addTo(window.radarMap);
          offlineOverlay.on("load", () => {
            fitFullMap();
            renderDemoMarkers(mapKey);
          });
          ensureLiveCheckTimer();
          setTimeout(fitFullMap, 100);
          setTimeout(fitFullMap, 300);
        }
        popup.classList.remove("show");
      });
    }

    // 視窗拖曳自適應
    let resizeTimer = null;
    window.addEventListener("resize", () => {
      clearTimeout(resizeTimer);
      resizeTimer = setTimeout(fitFullMap, 100);
    });

    // 雙擊置中
    window.addEventListener("dblclick", (e) => {
      if (e.target.closest(".control") || e.target.closest("#hud-settings-popup") || e.target.closest(".hud-mini-fab")) return;
      fitFullMap();
    });

    // 快捷鍵 [M] 切換控制面板 / [H] 純淨雷達模式
    let isPureMap = false;
    window.addEventListener("keydown", (e) => {
      if (e.target.tagName === "INPUT" || e.target.tagName === "TEXTAREA" || e.target.tagName === "SELECT") return;
      if (e.key === "m" || e.key === "M") {
        e.preventDefault();
        toggleControlPanel();
      } else if (e.key === "h" || e.key === "H") {
        e.preventDefault();
        isPureMap = !isPureMap;
        document.body.classList.toggle("pure-map-mode", isPureMap);
        const popup = document.getElementById("hud-settings-popup");
        if (popup) popup.classList.remove("show");
        showToast(isPureMap ? "純淨雷達模式 — 按 [H] 恢復介面" : "已恢復 HUD 介面", 2000);
      }
    });

    const checkMapTimer = setInterval(() => {
      if (window.radarMap) {
        clearInterval(checkMapTimer);
        setTimeout(fitFullMap, 300);
      }
    }, 200);

    console.log("[HUD Enhancement] Setup complete with CS2 native icons.");
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", initUI);
  } else {
    initUI();
  }
})();
