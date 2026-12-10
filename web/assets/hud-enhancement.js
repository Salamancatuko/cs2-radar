// CS2 DMA Radar - 25-Map Pool, Unpacked Complex Object Sprites & HiDPI Canvas 2D Vector Renderer

(function () {
  console.log("[HUD Enhancement] Initializing 25-Map Pool & Canvas 2D Vector Renderer...");

  // 1. 25 張官方與社群擴展地圖目錄 (含 MurkyYT/cs2-map-icons radar_info 精確邊界)
  const CS2_MAP_CATALOG = {
    // ── 競技 / 經典爆破 ──────────────────────────────────────────────
    "de_dust2":         { displayName: "Dust II (沙二)",        group: "競技 / 經典爆破", map: "/assets/de_dust2_radar.834c3cda.png",           bounds: [[-127, -247], [323, 202]] },
    "de_mirage":        { displayName: "Mirage (荒漠迷城)",     group: "競技 / 經典爆破", map: "/assets/de_mirage_radar.72b825fc.png",          bounds: [[-340, -322], [172, 188]] },
    "de_inferno":       { displayName: "Inferno (煉獄小鎮)",    group: "競技 / 經典爆破", map: "/assets/de_inferno_radar.07455701.png",         bounds: [[-112, -206], [380, 292]] },
    "de_nuke":          { displayName: "Nuke (核子危機)",       group: "競技 / 經典爆破", map: "/assets/de_nuke_radar.e648fa0e.png",            mapLower: "/assets/de_nuke_lower_radar.046e4ff6.png",    needChangeMap: true, lowerValue: -480,  bounds: [[-441, -329], [304, 357]] },
    "de_overpass":      { displayName: "Overpass (死亡遊樂園)", group: "競技 / 經典爆破", map: "/assets/de_overpass_radar.0a4edcb1.png",        bounds: [[-361, -479], [181, 42]] },
    "de_vertigo":       { displayName: "Vertigo (殞命大廈)",    group: "競技 / 經典爆破", map: "/assets/de_vertigo_radar.e4e7818d.png",         mapLower: "/assets/de_vertigo_lower_radar.a36691cb.png", needChangeMap: true, lowerValue: 11720, bounds: [[-223, -312], [172, 84]] },
    "de_ancient":       { displayName: "Ancient (遠古遺跡)",    group: "競技 / 經典爆破", map: "/assets/de_ancient_radar.0e7689cd.png",         bounds: [[-294, -289], [217, 213]] },
    "de_ancient_night": { displayName: "Ancient Night (夜戰)",  group: "競技 / 經典爆破", map: "/assets/radars/de_ancient_night_radar.png",     bounds: [[-295.6, -295.3], [216.4, 216.7]] },
    "de_anubis":        { displayName: "Anubis (阿努比斯)",     group: "競技 / 經典爆破", map: "/assets/de_anubis_radar.a117c55f.png",          bounds: [[-330, -315], [156, 185]] },
    "de_train":         { displayName: "Train (列車停放站)",    group: "競技 / 經典爆破", map: "/assets/radars/de_train_radar.png",             mapLower: "/assets/radars/de_train_lower_radar.png",     needChangeMap: true, lowerValue: -50,   bounds: [[-210.2, -230.8], [207.8, 187.2]] },
    "de_cache":         { displayName: "Cache (死城之謎)",      group: "競技 / 經典爆破", map: "/assets/radars/de_cache_radar.png",             bounds: [[-238.2, -200], [325, 363.2]] },
    "de_cbble":         { displayName: "Cobblestone (古堡)",    group: "競技 / 經典爆破", map: "/assets/radars/de_cbble_radar.png",             bounds: [[-212.62, -361.5], [271.2, 122.32]] },
    "de_dust":          { displayName: "Dust (沙一)",           group: "競技 / 經典爆破", map: "/assets/radars/de_dust_radar.png",              bounds: [[-207.1, -285], [407.3, 329.4]] },

    // ── 人質模式 ─────────────────────────────────────────────────────
    "cs_italy":         { displayName: "Italy (義大利)",        group: "人質模式",        map: "/assets/radars/cs_italy_radar.png",             bounds: [[-211.84, -264.7], [259.2, 206.34]] },
    "cs_office":        { displayName: "Office (辦公室)",       group: "人質模式",        map: "/assets/radars/cs_office_radar.png",            bounds: [[-234.04, -183.8], [185.8, 236.04]] },
    "cs_shelter":       { displayName: "Shelter (避難所)",      group: "人質模式",        map: "/assets/radars/cs_shelter_radar.png",           bounds: [[41.4, -344.88], [380.53, -5.74]] },

    // ── 軍備競賽 / 搭檔 / 社群圖池 ────────────────────────────────────
    "ar_baggage":       { displayName: "Baggage (行李工廠)",    group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/ar_baggage_radar.png",     mapLower: "/assets/radars/ar_baggage_lower_radar.png",   needChangeMap: true, lowerValue: -5,    bounds: [[-131.2, -131.6], [128.8, 128.4]] },
    "ar_shoots":        { displayName: "Shoots (竹林射擊場)",   group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/ar_shoots_radar.png",      bounds: [[-80, -136.8], [195.2, 138.4]] },
    "ar_shoots_night":  { displayName: "Shoots Night (夜戰)",   group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/ar_shoots_night_radar.png",bounds: [[-80, -136.8], [195.2, 138.4]] },
    "de_poseidon":      { displayName: "Poseidon (波塞冬)",     group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/de_poseidon_radar.png",    bounds: [[-191.84, -104.64], [116.64, 203.84]] },
    "de_boulder":       { displayName: "Boulder (巨岩)",        group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/de_boulder_radar.png",     bounds: [[1.27, -327.35], [293.02, -35.6]] },
    "de_debris":        { displayName: "Debris (廢墟)",         group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/de_debris_radar.png",      bounds: [[92.8, -301.52], [291.92, -102.4]] },
    "de_eldorado":      { displayName: "El Dorado (黃金國)",    group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/de_eldorado_radar.png",    bounds: [[45.6, -354.87], [257.12, -143.35]] },
    "de_fachwerk":      { displayName: "Fachwerk (木構小鎮)",   group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/de_fachwerk_radar.png",    bounds: [[25.95, -231.11], [287.46, 30.4]] },
    "rush_001":         { displayName: "Complex (Rush 001)",    group: "軍備競賽 / 搭檔 / 社群", map: "/assets/radars/rush_001_radar.png",       bounds: [[529.2, 174.4], [783.6, 428.8]] }
  };
  window.CS2_MAP_CATALOG = CS2_MAP_CATALOG;

  // 相容舊版 MAP_PREVIEWS 存取介面
  const MAP_PREVIEWS = {};
  Object.keys(CS2_MAP_CATALOG).forEach((k) => {
    MAP_PREVIEWS[k] = { url: CS2_MAP_CATALOG[k].map, bounds: CS2_MAP_CATALOG[k].bounds };
  });
  window.MAP_PREVIEWS = MAP_PREVIEWS;

  // CS2 官方隊友五色色票
  const CS2_COLORS = {
    0: "#53a4db", // Blue
    1: "#48a248", // Green
    2: "#fed000", // Yellow
    3: "#f6831d", // Orange
    4: "#a44cb2"  // Purple
  };
  window.CS2_COLORS = CS2_COLORS;

  // 高度差標記閾值 (遊戲單位，對應後端 LEVEL_HEIGHT = 115.0f)
  const Z_DIFF_THRESHOLD = 115;

  const PREFS_KEY = "cs2_hud_prefs";
  const DEFAULT_PREFS = {
    circleMask: false,
    showHealthText: false,
    crosshair: false,
    showFov: true,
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
        showFov: parsed.showFov === undefined ? true : Boolean(parsed.showFov),
        mapOpacity: clamp(Number(parsed.mapOpacity), 0.3, 1.0, DEFAULT_PREFS.mapOpacity),
        iconScale: clamp(Number(parsed.iconScale), 0.7, 1.6, DEFAULT_PREFS.iconScale)
      };
    } catch (e) {
      return Object.assign({}, DEFAULT_PREFS);
    }
  }

  function savePrefs(p) {
    try {
      localStorage.setItem(PREFS_KEY, JSON.stringify(p));
    } catch (e) {}
  }

  const prefs = loadPrefs();
  window.showHealthText = prefs.showHealthText;

  function applyVisualVars(p) {
    const root = document.documentElement;
    if (!root) return;
    root.style.setProperty("--hud-map-opacity", String(p.mapOpacity));
    root.style.setProperty("--hud-icon-scale", String(p.iconScale));
  }
  applyVisualVars(prefs);

  // 2. 複雜物件圖示預載器 (C4 / 拆彈包 / 人質 / 投擲物)
  const ICON_SOURCES = {
    c4: "/assets/icons/weapon_c4.png",
    defuser: "/assets/icons/defuser.svg",
    hostage: "/assets/icons/hostage.svg",
    smoke: "/assets/icons/weapon_smokegrenade.png",
    flashbang: "/assets/icons/weapon_flashbang.png",
    molotov: "/assets/icons/weapon_molotov.png",
    incgrenade: "/assets/icons/weapon_incgrenade.png",
    hegrenade: "/assets/icons/weapon_hegrenade.png",
    decoy: "/assets/icons/weapon_decoy.png"
  };

  const ICON_CACHE = {};
  let scheduleRedrawRef = null;

  Object.keys(ICON_SOURCES).forEach((key) => {
    const img = new Image();
    img.decoding = "async";
    img.onload = () => {
      ICON_CACHE[key] = { img: img, ready: true };
      if (scheduleRedrawRef) scheduleRedrawRef();
    };
    img.onerror = () => {
      ICON_CACHE[key] = { img: img, ready: false };
    };
    img.src = ICON_SOURCES[key];
    ICON_CACHE[key] = { img: img, ready: false };
  });

  function resolveObjectIconKey(obj) {
    const raw = String(obj.type || obj.kind || obj.name || obj.className || "").toLowerCase();
    if (!raw) return null;
    if (raw.includes("c4") || raw.includes("bomb")) return "c4";
    if (raw.includes("defus") || raw.includes("kit")) return "defuser";
    if (raw.includes("hostage")) return "hostage";
    if (raw.includes("smoke")) return "smoke";
    if (raw.includes("flash")) return "flashbang";
    if (raw.includes("molotov")) return "molotov";
    if (raw.includes("inc")) return "incgrenade";
    if (raw.includes("he")) return "hegrenade";
    if (raw.includes("decoy")) return "decoy";
    return null;
  }

  // 非阻塞 Toast 提示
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

  // 3. HiDPI HTML5 Canvas 2D 向量繪圖引擎
  let vectorCanvas = null;
  let vectorCtx = null;
  let boundMapInstance = null;
  let redrawPending = false;
  let lastLocalZ = null;
  let lastTrackedMap = "";
  const lastAlivePos = new Map();

  let latestRenderState = {
    players: [],
    rotateWithMap: false,
    options: { showEnemies: true, showTeammates: [true, true, true, true, true], mapName: "", worldObjects: [] }
  };

  function ensureVectorCanvas() {
    if (!window.radarMap || !window.radarMap.getContainer) return null;
    const container = window.radarMap.getContainer();
    if (!container) return null;

    if (!vectorCanvas || vectorCanvas.parentElement !== container) {
      if (vectorCanvas && vectorCanvas.parentElement) {
        vectorCanvas.parentElement.removeChild(vectorCanvas);
      }
      vectorCanvas = document.createElement("canvas");
      vectorCanvas.id = "hud-vector-canvas";
      container.appendChild(vectorCanvas);
      vectorCtx = vectorCanvas.getContext("2d");
    }

    if (boundMapInstance !== window.radarMap) {
      boundMapInstance = window.radarMap;
      window.radarMap.on("move zoom zoomend viewreset resize", scheduleRedraw);
    }

    const w = container.clientWidth || window.innerWidth;
    const h = container.clientHeight || window.innerHeight;
    const dpr = window.devicePixelRatio || 1;
    const bw = Math.max(1, Math.round(w * dpr));
    const bh = Math.max(1, Math.round(h * dpr));
    if (vectorCanvas.width !== bw || vectorCanvas.height !== bh) {
      vectorCanvas.width = bw;
      vectorCanvas.height = bh;
    }
    return { ctx: vectorCtx, width: w, height: h, dpr: dpr };
  }

  function scheduleRedraw() {
    if (redrawPending) return;
    redrawPending = true;
    requestAnimationFrame(() => {
      redrawPending = false;
      drawCanvasFrame();
    });
  }
  scheduleRedrawRef = scheduleRedraw;

  function drawBadgeIcon(ctx, key, cx, cy, size) {
    const entry = ICON_CACHE[key];
    if (!entry || !entry.ready) return;
    const img = entry.img;
    const iw = img.naturalWidth || 64;
    const ih = img.naturalHeight || 64;
    const ratio = iw / ih;
    const drawW = ratio >= 1 ? size : size * ratio;
    const drawH = ratio >= 1 ? size / ratio : size;

    ctx.save();
    ctx.shadowColor = "rgba(0, 0, 0, 0.9)";
    ctx.shadowBlur = 3;
    ctx.drawImage(img, cx - drawW / 2, cy - drawH / 2, drawW, drawH);
    ctx.restore();
  }

  function drawWorldObjects(ctx, map, objects, scale) {
    if (!Array.isArray(objects) || objects.length === 0) return;

    for (let i = 0; i < objects.length; i++) {
      const obj = objects[i];
      if (!obj || typeof obj.x !== "number" || typeof obj.y !== "number") continue;
      if (!Number.isFinite(obj.x) || !Number.isFinite(obj.y)) continue;

      const key = resolveObjectIconKey(obj);
      if (!key) continue;

      const pt = map.latLngToContainerPoint(L.latLng(obj.x / 10, obj.y / 10));
      if (!Number.isFinite(pt.x) || !Number.isFinite(pt.y)) continue;

      // 若煙霧或燃燒彈附帶半徑 (世界單位)，先繪製半透明區域光環
      if (obj.active !== false && (key === "smoke" || key === "molotov" || key === "incgrenade")) {
        const worldRadius = Number.isFinite(obj.radius) && obj.radius > 0 ? obj.radius : (key === "smoke" ? 144 : 130);
        const edgePt = map.latLngToContainerPoint(L.latLng((obj.x + worldRadius) / 10, obj.y / 10));
        const pxRadius = Math.hypot(edgePt.x - pt.x, edgePt.y - pt.y);
        if (Number.isFinite(pxRadius) && pxRadius > 4) {
          ctx.save();
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, pxRadius, 0, Math.PI * 2);
          if (key === "smoke") {
            ctx.fillStyle = "rgba(203, 213, 225, 0.28)";
            ctx.strokeStyle = "rgba(226, 232, 240, 0.65)";
          } else {
            ctx.fillStyle = "rgba(249, 115, 22, 0.24)";
            ctx.strokeStyle = "rgba(251, 146, 60, 0.75)";
          }
          ctx.lineWidth = 1.2 * scale;
          ctx.fill();
          ctx.stroke();
          ctx.restore();
        }
      }

      if (key === "c4") {
        const isPlanted = Boolean(obj.planted);
        const haloR = (isPlanted ? 13 : 11) * scale;
        ctx.save();
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, haloR, 0, Math.PI * 2);
        ctx.fillStyle = isPlanted ? "rgba(239, 68, 68, 0.30)" : "rgba(245, 158, 11, 0.28)";
        ctx.strokeStyle = isPlanted ? "#ef4444" : "#f59e0b";
        ctx.lineWidth = 1.6 * scale;
        ctx.fill();
        ctx.stroke();
        if (isPlanted && obj.beingDefused) {
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, haloR + 3.2 * scale, 0, Math.PI * 2);
          ctx.strokeStyle = "#38bdf8";
          ctx.lineWidth = 1.8 * scale;
          ctx.stroke();
        }
        ctx.restore();
      }

      const iconSize = key === "c4"
        ? ((obj.planted ? 22 : 20) * scale)
        : ((key === "hostage" || key === "defuser") ? 19 * scale : 17 * scale);
      drawBadgeIcon(ctx, key, pt.x, pt.y, iconSize);
    }
  }

  function drawDeadCross(ctx, x, y, scale) {
    const arm = 4.3 * scale;
    ctx.save();
    ctx.translate(x, y);
    ctx.lineCap = "round";
    ctx.beginPath();
    ctx.moveTo(-arm, -arm);
    ctx.lineTo(arm, arm);
    ctx.moveTo(arm, -arm);
    ctx.lineTo(-arm, arm);
    ctx.strokeStyle = "#090d16";
    ctx.lineWidth = 4.2 * scale;
    ctx.stroke();

    ctx.strokeStyle = "#9ca3af";
    ctx.lineWidth = 2.3 * scale;
    ctx.stroke();
    ctx.restore();
  }

  function drawElevationBar(ctx, x, y, r, dir, fillColor, scale) {
    // dir > 0 -> 上方 T；dir < 0 -> 下方倒 T (不隨 Yaw 旋轉，保持正立)
    const stemInner = r + 1.4 * scale;
    const barY = r + 5.2 * scale;
    const halfW = 4.4 * scale;

    const y0 = dir > 0 ? -stemInner : stemInner;
    const y1 = dir > 0 ? -barY : barY;

    ctx.save();
    ctx.translate(x, y);
    ctx.lineCap = "round";
    ctx.lineJoin = "round";

    ctx.beginPath();
    ctx.moveTo(0, y0);
    ctx.lineTo(0, y1);
    ctx.moveTo(-halfW, y1);
    ctx.lineTo(halfW, y1);

    ctx.strokeStyle = "#090d16";
    ctx.lineWidth = 3.0 * scale;
    ctx.stroke();

    ctx.strokeStyle = fillColor;
    ctx.lineWidth = 1.6 * scale;
    ctx.stroke();
    ctx.restore();
  }

  function drawAlivePlayer(ctx, s, x, y, angleDeg, scale, zDiff) {
    const isEnemy = Boolean(s.enemy);
    const isLocal = Boolean(s.localPlayer);
    const colorIdx = s.compTeammateColor;
    const teamColor = (colorIdx !== undefined && CS2_COLORS[colorIdx]) ? CS2_COLORS[colorIdx] : "#53a4db";
    const fillColor = isEnemy ? "#e51c23" : teamColor;
    const r = 5.0 * scale;
    const rad = (Number.isFinite(angleDeg) ? angleDeg : 0) * (Math.PI / 180);

    // 1. FOV 視野扇形 + 朝向小等腰三角形 (以中心旋轉)
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(rad);

    if (prefs.showFov) {
      const fovLen = (isLocal ? 36 : 26) * scale;
      const halfCone = 34 * (Math.PI / 180); // 68° FOV cone
      const grad = ctx.createRadialGradient(0, 0, r * 0.6, 0, 0, fovLen);
      grad.addColorStop(0, isLocal ? "rgba(255, 255, 255, 0.25)" : "rgba(255, 255, 255, 0.16)");
      grad.addColorStop(1, "rgba(255, 255, 255, 0)");

      ctx.beginPath();
      ctx.moveTo(0, 0);
      ctx.arc(0, 0, fovLen, -Math.PI / 2 - halfCone, -Math.PI / 2 + halfCone);
      ctx.closePath();
      ctx.fillStyle = grad;
      ctx.fill();
    }

    // 方向小等腰三角形 (置於圓點外緣)
    const tipY = -(r + 5.2 * scale);
    const baseY = -(r + 0.5 * scale);
    const halfBase = 3.1 * scale;
    ctx.beginPath();
    ctx.moveTo(0, tipY);
    ctx.lineTo(-halfBase, baseY);
    ctx.lineTo(halfBase, baseY);
    ctx.closePath();
    ctx.lineJoin = "round";
    ctx.fillStyle = isEnemy ? "#fecaca" : "#ffffff";
    ctx.strokeStyle = "#090d16";
    ctx.lineWidth = 1.2 * scale;
    ctx.stroke();
    ctx.fill();

    ctx.restore();

    // 2. 主體實心圓點 + 深色外描邊 (不旋轉)
    ctx.save();
    ctx.beginPath();
    ctx.arc(x, y, r, 0, Math.PI * 2);
    ctx.fillStyle = fillColor;
    ctx.fill();
    ctx.strokeStyle = "#090d16";
    ctx.lineWidth = 1.4 * scale;
    ctx.stroke();

    if (isLocal) {
      ctx.beginPath();
      ctx.arc(x, y, 2.2 * scale, 0, Math.PI * 2);
      ctx.strokeStyle = "rgba(255, 255, 255, 0.88)";
      ctx.lineWidth = 1.0 * scale;
      ctx.stroke();
    }
    ctx.restore();

    // 3. 高低差標記 (|zDiff| > 115 時補畫 T 或 倒 T)
    if (zDiff !== null && Number.isFinite(zDiff)) {
      if (zDiff > Z_DIFF_THRESHOLD) {
        drawElevationBar(ctx, x, y, r, +1, isEnemy ? "#fca5a5" : "#e2e8f0", scale);
      } else if (zDiff < -Z_DIFF_THRESHOLD) {
        drawElevationBar(ctx, x, y, r, -1, isEnemy ? "#fca5a5" : "#e2e8f0", scale);
      }
    } else if (s.sameLevel === false) {
      drawElevationBar(ctx, x, y, r, -1, isEnemy ? "#fca5a5" : "#e2e8f0", scale);
    }

    // 4. 攜帶 C4 / 拆彈包圖示角標與外環醒目標示
    const hasC4 = !!(s.hasC4 || s.carryingC4 || s.c4 || s.isC4Carrier);
    const hasDefuser = !!(s.hasDefuser || s.defuser || s.hasKit);
    if (hasC4) {
      ctx.save();
      ctx.beginPath();
      ctx.arc(x, y, r + 2.2 * scale, 0, Math.PI * 2);
      ctx.strokeStyle = "#f59e0b";
      ctx.lineWidth = 1.8 * scale;
      ctx.stroke();
      ctx.restore();
      drawBadgeIcon(ctx, "c4", x + r + 6.5 * scale, y - r - 3.0 * scale, 16 * scale);
    } else if (hasDefuser) {
      drawBadgeIcon(ctx, "defuser", x + r + 5.5 * scale, y - r - 2.5 * scale, 12 * scale);
    }

    // 5. 可選血量文字
    if (window.showHealthText && Number.isFinite(s.health)) {
      const hpText = String(s.health);
      const ty = y + r + ((zDiff !== null && zDiff < -Z_DIFF_THRESHOLD) ? 13 * scale : 10 * scale);
      ctx.save();
      ctx.font = `700 ${Math.round(10 * scale)}px "Segoe UI", system-ui, sans-serif`;
      ctx.textAlign = "center";
      ctx.textBaseline = "middle";
      ctx.lineJoin = "round";
      ctx.strokeStyle = "#000000";
      ctx.lineWidth = 2.6 * scale;
      ctx.strokeText(hpText, x, ty);
      ctx.fillStyle = isEnemy ? "#f87171" : fillColor;
      ctx.fillText(hpText, x, ty);
      ctx.restore();
    }
  }

  function drawCanvasFrame() {
    const surface = ensureVectorCanvas();
    if (!surface || !surface.ctx || !window.radarMap) return;
    const { ctx, width, height, dpr } = surface;

    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, width, height);

    if (!window.radarMap._loaded) return;

    const map = window.radarMap;
    const scale = prefs.iconScale;
    const { players, rotateWithMap, options } = latestRenderState;
    const showEnemies = options ? options.showEnemies !== false : true;
    const showTeammates = options && options.showTeammates ? options.showTeammates : [true, true, true, true, true];
    const worldObjects = options && Array.isArray(options.worldObjects) ? options.worldObjects : [];

    // 先更新本地玩家 Z 軸基準
    for (let i = 0; i < players.length; i++) {
      const p = players[i];
      if (p && p.localPlayer && typeof p.z === "number" && Number.isFinite(p.z)) {
        lastLocalZ = p.z;
      }
    }

    // 圖層順序: 世界物件 (炸彈/拆彈包/人質/投擲物) -> 陣亡 × -> 敵人 -> 隊友 -> 本地玩家
    drawWorldObjects(ctx, map, worldObjects, scale);

    const deadQueue = [];
    const enemyQueue = [];
    const teammateQueue = [];
    const localQueue = [];

    for (let i = 0; i < players.length; i++) {
      const s = players[i];
      if (!s) continue;

      // 過濾面板開關
      if (s.enemy && !showEnemies) continue;
      if (!s.enemy && s.compTeammateColor !== -1 && showTeammates[s.compTeammateColor] === false) continue;

      const key = String(s.entityAddress || s.entityPawnAddress || i);

      if (s.alive) {
        if (!Number.isFinite(s.x) || !Number.isFinite(s.y)) continue;
        lastAlivePos.set(key, { x: s.x, y: s.y, z: s.z });

        const pt = map.latLngToContainerPoint(L.latLng(s.x / 10, s.y / 10));
        if (!Number.isFinite(pt.x) || !Number.isFinite(pt.y)) continue;

        const zDiff = (typeof s.zDiff === "number" && Number.isFinite(s.zDiff))
          ? s.zDiff
          : (typeof s.z === "number" && Number.isFinite(s.z) && lastLocalZ !== null ? s.z - lastLocalZ : null);

        const angle = s.localPlayer ? (rotateWithMap ? s.angles : 0) : (s.angles || 0);
        const item = { s, pt, angle, zDiff };
        if (s.localPlayer) localQueue.push(item);
        else if (s.enemy) enemyQueue.push(item);
        else teammateQueue.push(item);
      } else {
        const cached = lastAlivePos.get(key);
        const rx = cached ? cached.x : s.x;
        const ry = cached ? cached.y : s.y;
        if (!Number.isFinite(rx) || !Number.isFinite(ry) || (rx === 0 && ry === 0)) continue;
        const pt = map.latLngToContainerPoint(L.latLng(rx / 10, ry / 10));
        if (!Number.isFinite(pt.x) || !Number.isFinite(pt.y)) continue;
        deadQueue.push({ pt });
      }
    }

    for (let i = 0; i < deadQueue.length; i++) {
      drawDeadCross(ctx, deadQueue[i].pt.x, deadQueue[i].pt.y, scale);
    }
    for (let i = 0; i < enemyQueue.length; i++) {
      const it = enemyQueue[i];
      drawAlivePlayer(ctx, it.s, it.pt.x, it.pt.y, it.angle, scale, it.zDiff);
    }
    for (let i = 0; i < teammateQueue.length; i++) {
      const it = teammateQueue[i];
      drawAlivePlayer(ctx, it.s, it.pt.x, it.pt.y, it.angle, scale, it.zDiff);
    }
    for (let i = 0; i < localQueue.length; i++) {
      const it = localQueue[i];
      drawAlivePlayer(ctx, it.s, it.pt.x, it.pt.y, it.angle, scale, it.zDiff);
    }
  }

  // 主入口: 由 index.a46c1b80.js updatePlayerMarker 直接呼叫
  window.renderCS2RadarCanvas = function (players, rotateWithMap, options) {
    const mapName = (options && options.mapName) || "";
    if (mapName && mapName !== lastTrackedMap) {
      lastTrackedMap = mapName;
      lastAlivePos.clear();
      lastLocalZ = null;
    }
    latestRenderState = {
      players: Array.isArray(players) ? players : [],
      rotateWithMap: Boolean(rotateWithMap),
      options: options || { showEnemies: true, showTeammates: [true, true, true, true, true], worldObjects: [] }
    };
    scheduleRedraw();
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
  let offlineDemoActive = false;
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
      scheduleRedraw();
    } catch (e) {}
  }
  window.fitFullMap = fitFullMap;

  function clearOfflinePreview() {
    if (window.radarMap && offlineOverlay) {
      window.radarMap.removeLayer(offlineOverlay);
    }
    offlineOverlay = null;
    offlineDemoActive = false;
    currentOfflineMap = "";
    lastAlivePos.clear();
    if (liveCheckTimer) {
      clearInterval(liveCheckTimer);
      liveCheckTimer = null;
    }
    latestRenderState = {
      players: [],
      rotateWithMap: false,
      options: { showEnemies: true, showTeammates: [true, true, true, true, true], worldObjects: [] }
    };
    scheduleRedraw();
  }

  function ensureLiveCheckTimer() {
    if (liveCheckTimer) return;
    liveCheckTimer = setInterval(() => {
      if (!offlineOverlay && !offlineDemoActive) {
        clearInterval(liveCheckTimer);
        liveCheckTimer = null;
        return;
      }
      if (window.radarMap) {
        let hasGameMap = false;
        window.radarMap.eachLayer((l) => {
          if (l !== offlineOverlay && l._image) hasGameMap = true;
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

  // 根據任一張地圖實際 bounds 生成置中離線示範標記 (含向量人物/高低差T/陣亡× + 解包物件)
  function renderDemoScene(mapKey) {
    const info = CS2_MAP_CATALOG[mapKey];
    if (!info || !window.radarMap) return;
    const [[latMin, lngMin], [latMax, lngMax]] = info.bounds;
    const cx = ((latMin + latMax) / 2) * 10;
    const cy = ((lngMin + lngMax) / 2) * 10;
    const sx = ((latMax - latMin) / 4) * 10;
    const sy = ((lngMax - lngMin) / 4) * 10;

    const demoPlayers = [
      { entityAddress: 101, x: cx - 0.1 * sx, y: cy - 0.1 * sy, z: 0,    localPlayer: true,  alive: true,  compTeammateColor: 0, angles: -35, health: 100 },
      { entityAddress: 102, x: cx - 0.5 * sx, y: cy - 0.3 * sy, z: 20,   localPlayer: false, alive: true,  compTeammateColor: 2, angles: 25,  health: 100, hasC4: true },
      { entityAddress: 103, x: cx - 0.3 * sx, y: cy + 0.4 * sy, z: 0,    localPlayer: false, alive: true,  compTeammateColor: 1, angles: -85, health: 92,  hasDefuser: true },
      { entityAddress: 104, x: cx + 0.2 * sx, y: cy + 0.5 * sy, z: 10,   localPlayer: false, alive: true,  compTeammateColor: 3, angles: -120, health: 68 },
      { entityAddress: 105, x: cx - 0.2 * sx, y: cy + 0.2 * sy, z: 0,    localPlayer: false, alive: false, compTeammateColor: 4, angles: 0,   health: 0 },
      { entityAddress: 201, x: cx + 0.4 * sx, y: cy - 0.2 * sy, z: 0,    enemy: true, alive: true, sameLevel: true,  zDiff: 0,    angles: 145, health: 100 },
      { entityAddress: 202, x: cx + 0.6 * sx, y: cy + 0.1 * sy, z: 180,  enemy: true, alive: true, sameLevel: false, zDiff: 180,  angles: 190, health: 84 },
      { entityAddress: 203, x: cx + 0.1 * sx, y: cy - 0.6 * sy, z: -165, enemy: true, alive: true, sameLevel: false, zDiff: -165, angles: 70,  health: 45 },
      { entityAddress: 204, x: cx + 0.5 * sx, y: cy - 0.5 * sy, z: 0,    enemy: true, alive: false, sameLevel: true,  zDiff: 0,    angles: 0,   health: 0 }
    ];

    const demoObjects = [
      { type: "c4",         x: cx + 0.32 * sx, y: cy + 0.32 * sy },
      { type: "defuser",    x: cx - 0.45 * sx, y: cy + 0.12 * sy },
      { type: "smoke",      x: cx + 0.15 * sx, y: cy + 0.05 * sy, radius: 144 },
      { type: "molotov",    x: cx + 0.48 * sx, y: cy - 0.05 * sy, radius: 130 },
      { type: "flashbang",  x: cx - 0.05 * sx, y: cy - 0.35 * sy },
      { type: "hegrenade",  x: cx + 0.25 * sx, y: cy - 0.42 * sy }
    ];
    if (mapKey.startsWith("cs_")) {
      demoObjects.push({ type: "hostage", x: cx + 0.55 * sx, y: cy + 0.35 * sy });
    }

    offlineDemoActive = true;
    lastAlivePos.clear();
    lastAlivePos.set("105", { x: cx - 0.2 * sx, y: cy + 0.2 * sy, z: 0 });
    lastAlivePos.set("204", { x: cx + 0.5 * sx, y: cy - 0.5 * sy, z: 0 });

    window.renderCS2RadarCanvas(demoPlayers, true, {
      showEnemies: true,
      showTeammates: [true, true, true, true, true],
      mapName: mapKey,
      worldObjects: demoObjects
    });
  }

  function populateMapSelector(sel) {
    const groups = {};
    Object.keys(CS2_MAP_CATALOG).forEach((key) => {
      const item = CS2_MAP_CATALOG[key];
      if (!groups[item.group]) groups[item.group] = [];
      groups[item.group].push({ key: key, label: item.displayName });
    });

    sel.innerHTML = '<option value="">🗺️ 離線測試地圖 (25張)...</option>';
    Object.keys(groups).forEach((gName) => {
      const og = document.createElement("optgroup");
      og.label = gName;
      groups[gName].forEach((m) => {
        const opt = document.createElement("option");
        opt.value = m.key;
        opt.textContent = m.label;
        og.appendChild(opt);
      });
      sel.appendChild(og);
    });
    const clearOpt = document.createElement("option");
    clearOpt.value = "__clear__";
    clearOpt.textContent = "❌ 清除離線預覽";
    sel.appendChild(clearOpt);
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
        <button id="btn-toggle-fov" class="hud-action-btn"></button>
        <button id="btn-toggle-hp" class="hud-action-btn"></button>
        <button id="btn-crosshair" class="hud-action-btn"></button>
        <div class="hud-slider-row">
          <div class="hud-slider-head"><span>🗺️ 地圖透明度</span><span id="val-map-opacity"></span></div>
          <input id="rng-map-opacity" class="hud-slider" type="range" min="0.3" max="1.0" step="0.05">
        </div>
        <div class="hud-slider-row">
          <div class="hud-slider-head"><span>🔎 向量圖標縮放</span><span id="val-icon-scale"></span></div>
          <input id="rng-icon-scale" class="hud-slider" type="range" min="0.7" max="1.6" step="0.05">
        </div>
        <button id="btn-reset-cache" class="hud-action-btn" style="color:#f87171;">🧹 校準重設坐標 (清除緩存)</button>
        <div style="margin-top:2px;">
          <select id="select-test-map" class="hud-action-btn" style="text-align:left;"></select>
        </div>
        <div class="hud-popup-hint">[M] 選單開關 · [H] 純淨雷達<br>雙擊地圖一鍵居中全局</div>
      `;
      document.body.appendChild(popup);

      const selMap = document.getElementById("select-test-map");
      populateMapSelector(selMap);

      const btnCircle = document.getElementById("btn-circle-mask");
      const btnFov = document.getElementById("btn-toggle-fov");
      const btnHp = document.getElementById("btn-toggle-hp");
      const btnCross = document.getElementById("btn-crosshair");
      const rngOpacity = document.getElementById("rng-map-opacity");
      const valOpacity = document.getElementById("val-map-opacity");
      const rngScale = document.getElementById("rng-icon-scale");
      const valScale = document.getElementById("val-icon-scale");

      function syncControlsUI() {
        btnCircle.classList.toggle("active", isCircleMask);
        btnFov.innerText = prefs.showFov ? "👁️ 視野扇形: 開" : "👁️ 視野扇形: 關";
        btnFov.classList.toggle("active", prefs.showFov);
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

      btnFov.addEventListener("click", () => {
        prefs.showFov = !prefs.showFov;
        savePrefs(prefs);
        syncControlsUI();
        scheduleRedraw();
      });

      btnHp.addEventListener("click", () => {
        window.showHealthText = !window.showHealthText;
        prefs.showHealthText = window.showHealthText;
        savePrefs(prefs);
        syncControlsUI();
        scheduleRedraw();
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
        scheduleRedraw();
      });

      document.getElementById("btn-reset-cache").addEventListener("click", () => {
        resetCorruptBounds();
        const origResetBtn = document.querySelector(".reset-btn");
        if (origResetBtn) origResetBtn.click();
        showToast("已重設所有地圖邊界緩存");
        popup.classList.remove("show");
        setTimeout(fitFullMap, 100);
      });

      selMap.addEventListener("change", (e) => {
        const mapKey = e.target.value;
        if (mapKey === "__clear__") {
          clearOfflinePreview();
          selMap.value = "";
          showToast("已清除離線預覽圖層");
          popup.classList.remove("show");
          return;
        }
        if (mapKey && CS2_MAP_CATALOG[mapKey] && window.radarMap) {
          clearOfflinePreview();
          currentOfflineMap = mapKey;
          const mapData = CS2_MAP_CATALOG[mapKey];
          offlineOverlay = L.imageOverlay(mapData.map, mapData.bounds, { opacity: 1, interactive: true });
          offlineOverlay.addTo(window.radarMap);
          offlineOverlay.on("load", () => {
            fitFullMap();
            renderDemoScene(mapKey);
          });
          ensureLiveCheckTimer();
          setTimeout(() => {
            fitFullMap();
            renderDemoScene(mapKey);
          }, 120);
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
        ensureVectorCanvas();
        setTimeout(fitFullMap, 300);
      }
    }, 200);

    console.log("[HUD Enhancement] Setup complete with 25-map catalog & HiDPI Canvas 2D vector engine.");
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", initUI);
  } else {
    initUI();
  }
})();
