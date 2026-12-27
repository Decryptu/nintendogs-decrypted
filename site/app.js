(() => {
  "use strict";

  const STORAGE_KEY = "nintendogs_decrypted_hub_v3";
  const REPO_API = "https://api.github.com/repos/Decryptu/nintendogs-decrypted/releases/latest";
  const RELEASES_FALLBACK = "https://github.com/Decryptu/nintendogs-decrypted/releases/latest";
  const AP_BASE_ID = 5400000;

  const EDITION_META = {
    dachshund: {
      code: "ADGE",
      label: "Dachshund & Friends",
      starters: "Miniature Dachshund, Golden Retriever, Beagle, Pug, Siberian Husky, Shih Tzu"
    },
    chihuahua: {
      code: "AD3E",
      label: "Chihuahua & Friends",
      starters: "Chihuahua, German Shepherd, Boxer, Cavalier King Charles Spaniel, Yorkshire Terrier, Shetland Sheepdog"
    },
    labrador: {
      code: "AD2E",
      label: "Lab & Friends",
      starters: "Labrador Retriever, Miniature Schnauzer, Toy Poodle, Pembroke Welsh Corgi, Miniature Pinscher, Shiba Inu"
    },
    shiba: {
      code: "ADGJ",
      label: "Shiba & Friends",
      starters: "Shiba Inu, Shetland Sheepdog, Toy Poodle, Pembroke Welsh Corgi, Miniature Pinscher, Cavalier King Charles"
    },
    dalmatian: {
      code: "AD5E",
      label: "Dalmatian & Friends",
      starters: "Dalmatian, Boxer, German Shepherd, Golden Retriever, Beagle, Yorkshire Terrier"
    },
    best_friends: {
      code: "AD6E",
      label: "Best Friends",
      starters: "Golden Retriever, Labrador Retriever, Beagle, Miniature Dachshund, German Shepherd, Yorkshire Terrier"
    }
  };

  const MODE_META = {
    solo: {
      build: "Archipelago",
      desc: "Run the Archipelago build with any seed number for an instant offline randomized run:",
      cmd: "./nintendogs_native --ap-solo 12345",
      tip: "Play Solo Tip: Generates a sphere-verified, guaranteed-beatable 52-location seed offline — no Archipelago server needed."
    },
    multi: {
      build: "Archipelago",
      desc: "Connect directly to a live Archipelago room (or open the in-game AP Panel via F1 / Tab):",
      cmd: "./nintendogs_native --ap-connect archipelago.gg:38281 Trainer1",
      tip: "Multiworld Tip: Generate your Nintendogs.yaml in the YAML Builder tab and install nintendogs.apworld on the host."
    },
    vanilla: {
      build: "Vanilla",
      desc: "Launch the standalone native PC port with 16:9 widescreen and 60 FPS (no randomizer):",
      cmd: "./nintendogs_native --rom assets/nintendogs-dachshund-usa.nds",
      tip: "Vanilla Tip: Press Q anytime to cycle 16:9 PiP, Classic Stacked, and Side-by-Side DS layouts."
    }
  };

  const CONTEST_TYPES = ["Disc", "Agility", "Obedience"];
  const CONTEST_CLASSES = ["Beginner", "Open", "Expert", "Master", "Championship"];
  const TRICK_NAMES = ["Call Dog", "Sit", "Shake", "Lie Down", "Roll Over", "Spin", "Jump", "Speak", "Play Dead", "Beg"];
  const TP_MILESTONES = [1000, 2000, 4000, 8000, 14000, 20000];
  const SHOP_MILESTONES = [
    "First Toy Purchase",
    "First Accessory Purchase",
    "First Record Purchase",
    "Gourmet Food Restock",
    "First Interior Renovation",
    "VIP Kennel Member"
  ];

  // Coordinates of the 15 Walk Present (?) nodes along the SVG Neighborhood Walk Loop
  const WALK_NODE_COORDS = [
    [164, 138], [212, 95],  [280, 77],  [355, 72],  [430, 74],
    [515, 77],  [605, 82],  [695, 96],  [752, 145], [761, 210],
    [728, 272], [658, 312], [570, 326], [460, 324], [345, 318]
  ];

  // Persistent state (never stores passwords)
  let saved = {
    items: { disc: 0, agility: 0, obedience: 0, flying_disc: 0, trick_book: 0 },
    checked: [],
    checklist: {},
    sound: false,
    liveAddress: "",
    liveSlot: ""
  };
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw) {
      const parsed = JSON.parse(raw);
      if (parsed && typeof parsed === "object") {
        saved.items = Object.assign(saved.items, parsed.items || {});
        saved.checked = Array.isArray(parsed.checked) ? parsed.checked : [];
        saved.checklist = parsed.checklist || {};
        saved.sound = Boolean(parsed.sound);
        saved.liveAddress = String(parsed.liveAddress || "");
        saved.liveSlot = String(parsed.liveSlot || "");
      }
    }
  } catch (_) {}

  const checkedSet = new Set(saved.checked);
  let activeFilter = "all";
  let activeRegion = "all";
  let searchQuery = "";
  let liveConnected = false;
  let roomTracker = null;
  let spoilerData = null; // { players, byPlayer }
  let spoilerPlayer = "";
  let spoilerRevealUnfound = false;
  let audioCtx = null;

  function persist() {
    try {
      saved.checked = Array.from(checkedSet);
      localStorage.setItem(STORAGE_KEY, JSON.stringify(saved));
    } catch (_) {}
  }

  function playTap(freq = 660) {
    if (!saved.sound) return;
    try {
      const AC = window.AudioContext || window.webkitAudioContext;
      if (!AC) return;
      if (!audioCtx) audioCtx = new AC();
      if (audioCtx.state === "suspended") audioCtx.resume();
      const now = audioCtx.currentTime;
      const osc = audioCtx.createOscillator();
      const gain = audioCtx.createGain();
      osc.type = "triangle";
      osc.frequency.setValueAtTime(freq, now);
      osc.frequency.exponentialRampToValueAtTime(freq * 1.18, now + 0.06);
      gain.gain.setValueAtTime(0.08, now);
      gain.gain.exponentialRampToValueAtTime(0.001, now + 0.11);
      osc.connect(gain);
      gain.connect(audioCtx.destination);
      osc.start(now);
      osc.stop(now + 0.12);
    } catch (_) {}
  }

  // Live DS Clock
  function updateClock() {
    const el = document.getElementById("dsClock");
    if (!el) return;
    const d = new Date();
    const days = ["Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"];
    const hh = String(d.getHours()).padStart(2, "0");
    const mm = String(d.getMinutes()).padStart(2, "0");
    el.textContent = `${days[d.getDay()]} ${hh}:${mm}`;
  }
  updateClock();
  setInterval(updateClock, 15000);

  // Sound toggle
  const soundBtn = document.getElementById("soundToggle");
  const soundLabel = document.getElementById("soundLabel");
  function syncSoundUi() {
    soundBtn.setAttribute("aria-pressed", saved.sound ? "true" : "false");
    soundLabel.textContent = saved.sound ? "Sound: On" : "Sound: Off";
  }
  soundBtn.addEventListener("click", () => {
    saved.sound = !saved.sound;
    persist();
    syncSoundUi();
    if (saved.sound) playTap(784);
  });
  syncSoundUi();

  // Tab navigation
  const tabs = Array.from(document.querySelectorAll(".nd-cube[data-tab]"));
  const panes = Array.from(document.querySelectorAll(".nd-screen"));

  function activateTab(tabId, silent = false) {
    if (!document.getElementById(`pane-${tabId}`)) tabId = "setup";
    tabs.forEach((btn) => {
      const active = btn.dataset.tab === tabId;
      btn.classList.toggle("is-active", active);
      btn.setAttribute("aria-selected", active ? "true" : "false");
    });
    panes.forEach((pane) => {
      pane.hidden = pane.id !== `pane-${tabId}`;
    });
    if (window.location.hash !== `#${tabId}`) {
      history.replaceState(null, "", `#${tabId}`);
    }
    if (!silent) playTap(620);
  }

  tabs.forEach((btn) => btn.addEventListener("click", () => activateTab(btn.dataset.tab)));
  document.querySelectorAll("[data-jump]").forEach((link) => {
    link.addEventListener("click", (e) => {
      e.preventDefault();
      activateTab(link.dataset.jump);
    });
  });

  document.addEventListener("keydown", (e) => {
    const tag = (e.target && e.target.tagName) || "";
    if (tag === "INPUT" || tag === "SELECT" || tag === "TEXTAREA") return;
    const order = ["setup", "yaml", "tracker", "features", "download"];
    if (e.key >= "1" && e.key <= "5") {
      activateTab(order[Number(e.key) - 1]);
    } else if (e.key === "m" || e.key === "M") {
      soundBtn.click();
    }
  });

  // Setup mode switcher & checklist persistence
  const modeBtns = Array.from(document.querySelectorAll(".nd-seg[data-mode]"));
  function setMode(mode) {
    const m = MODE_META[mode] || MODE_META.solo;
    modeBtns.forEach((b) => b.classList.toggle("is-active", b.dataset.mode === mode));
    document.getElementById("modeBuildName").textContent = m.build;
    document.getElementById("modeDesc").textContent = m.desc;
    document.getElementById("modeCmd").textContent = m.cmd;
    document.getElementById("modeTip").innerHTML = `<strong>${m.tip.split(":")[0]}:</strong>${m.tip.slice(m.tip.indexOf(":") + 1)}`;
  }
  modeBtns.forEach((btn) => {
    btn.addEventListener("click", () => {
      setMode(btn.dataset.mode);
      playTap(700);
    });
  });
  setMode("solo");

  document.querySelectorAll("#setupChecklist input[data-check]").forEach((cb) => {
    cb.checked = Boolean(saved.checklist[cb.dataset.check]);
    cb.addEventListener("change", () => {
      saved.checklist[cb.dataset.check] = cb.checked;
      persist();
      playTap(cb.checked ? 840 : 480);
    });
  });

  document.querySelectorAll(".copy-btn[data-copy-target]").forEach((btn) => {
    btn.addEventListener("click", async () => {
      const target = document.getElementById(btn.dataset.copyTarget);
      if (!target) return;
      try {
        await navigator.clipboard.writeText(target.textContent);
        const orig = btn.textContent;
        btn.textContent = "Copied!";
        playTap(880);
        setTimeout(() => { btn.textContent = orig; }, 1200);
      } catch (_) {}
    });
  });

  // YAML Builder
  function clampInt(val, min, max, fallback) {
    const n = parseInt(val, 10);
    if (Number.isNaN(n)) return fallback;
    return Math.max(min, Math.min(max, n));
  }

  function yamlScalar(s) {
    if (/[:#\[\]{},&*!?|>'\"%@`\n\r]/.test(s)) return JSON.stringify(s);
    return s;
  }

  function getYamlConfig() {
    const rawName = document.getElementById("slotName").value.trim() || "Trainer1";
    const edition = document.getElementById("edition").value;
    const goal = document.getElementById("goal").value;
    const trophies = clampInt(document.getElementById("requiredTrophies").value, 3, 15, 10);
    const tpGoal = clampInt(document.getElementById("trainerPointsGoal").value, 2000, 20000, 14000);
    const trap = clampInt(document.getElementById("trapChance").value, 0, 50, 10);
    const walk = document.getElementById("walkBoxes").checked;
    const tricks = document.getElementById("trickMastery").checked;
    return { rawName, edition, goal, trophies, tpGoal, trap, walk, tricks };
  }

  function getEffectiveConfig() {
    const c = getYamlConfig();
    if (liveConnected && roomTracker && roomTracker.slotData) {
      const sd = roomTracker.slotData;
      return {
        rawName: roomTracker.slot || c.rawName,
        edition: EDITION_META[sd.edition] ? sd.edition : c.edition,
        goal: ["championship_sweep", "trainer_points", "trophy_hunt"].includes(sd.goal) ? sd.goal : c.goal,
        trophies: sd.required_trophies != null ? clampInt(sd.required_trophies, 3, 15, c.trophies) : c.trophies,
        tpGoal: sd.trainer_points_goal != null ? clampInt(sd.trainer_points_goal, 2000, 20000, c.tpGoal) : c.tpGoal,
        walk: sd.include_walk_boxes != null ? Boolean(sd.include_walk_boxes) : c.walk,
        tricks: sd.include_trick_mastery != null ? Boolean(sd.include_trick_mastery) : c.tricks,
      };
    }
    return c;
  }

  function buildYaml() {
    const c = getYamlConfig();
    return `name: ${yamlScalar(c.rawName)}
game: Nintendogs
requires:
  version: 0.5.0

Nintendogs:
  goal: ${c.goal}
  required_trophies: ${c.trophies}
  trainer_points_goal: ${c.tpGoal}
  include_walk_boxes: ${c.walk}
  include_trick_mastery: ${c.tricks}
  trap_chance: ${c.trap}
  edition: ${c.edition}
`;
  }

  function refreshYaml() {
    const c = getYamlConfig();
    document.getElementById("valTrophies").textContent = c.trophies;
    document.getElementById("valTpGoal").textContent = c.tpGoal;
    document.getElementById("valTrap").textContent = `${c.trap}%`;
    document.getElementById("fieldTrophies").classList.toggle("is-dim", c.goal !== "trophy_hunt");
    document.getElementById("fieldTpGoal").classList.toggle("is-dim", c.goal !== "trainer_points");

    const em = EDITION_META[c.edition] || EDITION_META.dachshund;
    document.getElementById("editionRoster").textContent = `Starters: ${em.starters}`;
    document.getElementById("activeEditionBadge").textContent = `${em.code} · ${em.label}`;

    const totalLocs = 15 + 6 + 6 + (c.walk ? 15 : 0) + (c.tricks ? 10 : 0);
    document.getElementById("yamlPoolSummary").textContent = `Active locations: ${totalLocs} checks (${c.trap}% trap chance)`;
    document.getElementById("yamlPreview").textContent = buildYaml();
    renderTracker();
  }

  document.querySelectorAll("#slotName,#edition,#goal,#requiredTrophies,#trainerPointsGoal,#trapChance,#walkBoxes,#trickMastery")
    .forEach((el) => {
      el.addEventListener("input", refreshYaml);
      el.addEventListener("change", refreshYaml);
    });

  document.getElementById("copyYaml").addEventListener("click", async () => {
    const btn = document.getElementById("copyYaml");
    try {
      await navigator.clipboard.writeText(buildYaml());
      btn.textContent = "Copied!";
      playTap(880);
      setTimeout(() => { btn.textContent = "Copy"; }, 1200);
    } catch (_) {}
  });

  document.getElementById("downloadYaml").addEventListener("click", () => {
    const blob = new Blob([buildYaml()], { type: "text/yaml" });
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = "Nintendogs.yaml";
    a.click();
    playTap(920);
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  });

  // Active items (live session overrides manual counts when connected with items_handling > 0)
  function getActiveItems() {
    if (liveConnected && roomTracker && roomTracker.itemsHandling !== 0) {
      return roomTracker.receivedCounts;
    }
    return saved.items;
  }

  function isLocationChecked(loc) {
    if (liveConnected && roomTracker) {
      return roomTracker.checkedIds.has(loc.apId);
    }
    return checkedSet.has(loc.id);
  }

  function getHintForLocation(loc) {
    if (!liveConnected || !roomTracker || !Array.isArray(roomTracker.hints)) return null;
    return roomTracker.hints.find(
      (h) => h.finderSlot === roomTracker.ownSlot && h.locId === loc.apId && !h.found
    ) || null;
  }

  function getRewardText(loc, isChk, hint) {
    if (liveConnected && roomTracker) {
      const sc = roomTracker.scouted.get(loc.apId);
      if (sc) {
        return sc.isForeign ? `${sc.itemName} → ${sc.playerName}` : sc.itemName;
      }
      if (hint) {
        const who = hint.receiverSlot !== roomTracker.ownSlot ? ` → ${hint.receiverName}` : "";
        return `Hint: ${hint.itemName}${who}`;
      }
    }
    if (spoilerData && spoilerPlayer) {
      const pmap = spoilerData.byPlayer.get(spoilerPlayer);
      const entry = pmap && pmap.get(loc.id);
      if (entry && (isChk || spoilerRevealUnfound)) {
        const who = entry.receiverName && entry.receiverName !== spoilerPlayer ? ` → ${entry.receiverName}` : "";
        return `${entry.itemName}${who}`;
      }
    }
    return "";
  }

  // Exact apworld/nintendogs/rules.py reachability + human-readable missing requirement string
  function buildLocationGroups() {
    const st = getActiveItems();
    const cfg = getEffectiveConfig();
    const permits = st.disc + st.agility + st.obedience;
    const totalProg = permits + st.trick_book;

    const discLocs = [];
    const agilityLocs = [];
    const obedienceLocs = [];
    const contestBuckets = [discLocs, agilityLocs, obedienceLocs];

    for (let t = 0; t < CONTEST_TYPES.length; ++t) {
      const ctype = CONTEST_TYPES[t];
      const key = ctype.toLowerCase();
      for (let i = 0; i < CONTEST_CLASSES.length; ++i) {
        const apId = AP_BASE_ID + 1000 + t * 10 + i;
        const ok = i === 0 || (st[key] >= i && (ctype !== "Disc" || st.flying_disc >= 1));
        const missing = [];
        if (i > 0 && st[key] < i) missing.push(`${i} ${ctype} Permit${i > 1 ? "s" : ""}`);
        if (i > 0 && ctype === "Disc" && st.flying_disc < 1) missing.push("Flying Disc");
        contestBuckets[t].push({
          id: `${ctype} ${CONTEST_CLASSES[i]} Gold`,
          apId,
          region: key,
          reachable: ok,
          req: missing.length ? `Needs: ${missing.join(" + ")}` : ""
        });
      }
    }

    const walks = [];
    if (cfg.walk) {
      for (let i = 1; i <= 15; ++i) {
        const need = i <= 5 ? 0 : (i <= 10 ? 1 : 2);
        const ok = totalProg >= need;
        walks.push({
          id: `Walk Present #${i}`,
          apId: AP_BASE_ID + 2000 + i,
          region: "walk",
          walkIndex: i - 1,
          reachable: ok,
          req: ok ? "" : `Needs: ${need} Permit/Trick Book`
        });
      }
    }

    const tricks = [];
    if (cfg.tricks) {
      TRICK_NAMES.forEach((t, idx) => {
        const ok = idx < 5 || st.trick_book >= 1;
        tricks.push({
          id: `Master Trick: ${t}`,
          apId: AP_BASE_ID + 3000 + idx,
          region: "home",
          reachable: ok,
          req: ok ? "" : "Needs: 1 Trick Book"
        });
      });
    }

    const tps = TP_MILESTONES.map((tp, idx) => {
      const need = tp <= 2000 ? 0 : (tp <= 4000 ? 2 : (tp <= 8000 ? 4 : (tp <= 14000 ? 6 : 9)));
      const ok = permits >= need;
      return {
        id: `Trainer Points: ${tp}`,
        apId: AP_BASE_ID + 4000 + idx,
        region: "home",
        reachable: ok,
        req: ok ? "" : `Needs: ${need} Total Permits`
      };
    });

    const shops = SHOP_MILESTONES.map((s, idx) => ({
      id: s,
      apId: AP_BASE_ID + 4100 + idx,
      region: "shop",
      reachable: true,
      req: ""
    }));

    const groups = [
      { key: "disc", title: "Disc Park Contests (5)", items: discLocs },
      { key: "agility", title: "Agility Arena Contests (5)", items: agilityLocs },
      { key: "obedience", title: "Obedience Theater Contests (5)", items: obedienceLocs },
      { key: "home", title: `Home · Tricks & Trainer Points (${tricks.length + tps.length})`, items: [...tricks, ...tps] },
      { key: "shop", title: "Supplies Shop Milestones (6)", items: shops }
    ];
    if (walks.length > 0) {
      groups.splice(3, 0, { key: "walk", title: `Neighborhood Walk Presents (${walks.length})`, items: walks });
    }
    return groups;
  }

  function isGoalReachable(groups) {
    const c = getEffectiveConfig();
    const contestItems = groups.filter((g) => ["disc", "agility", "obedience"].includes(g.key)).flatMap((g) => g.items);
    const homeItems = (groups.find((g) => g.key === "home")?.items) || [];

    if (c.goal === "championship_sweep") {
      return ["Disc Championship Gold", "Agility Championship Gold", "Obedience Championship Gold"]
        .every((name) => contestItems.find((x) => x.id === name)?.reachable);
    }
    if (c.goal === "trainer_points") {
      const target = TP_MILESTONES.find((v) => v >= c.tpGoal) || TP_MILESTONES[TP_MILESTONES.length - 1];
      return Boolean(homeItems.find((x) => x.id === `Trainer Points: ${target}`)?.reachable);
    }
    const reachableGold = contestItems.filter((x) => x.reachable).length;
    return reachableGold >= c.trophies;
  }

  // Interactive SVG Neighborhood Map Renderer
  const SVG_NS = "http://www.w3.org/2000/svg";
  function svgEl(tag, attrs = {}) {
    const el = document.createElementNS(SVG_NS, tag);
    for (const [k, v] of Object.entries(attrs)) el.setAttribute(k, String(v));
    return el;
  }

  const mapTooltip = document.getElementById("mapTooltip");
  function showMapTooltip(ev, title, line1, line2 = "") {
    if (!mapTooltip) return;
    const wrap = mapTooltip.parentElement.getBoundingClientRect();
    mapTooltip.innerHTML = "";
    const strong = document.createElement("strong");
    strong.textContent = title;
    mapTooltip.appendChild(strong);
    if (line1) {
      const d1 = document.createElement("div");
      d1.textContent = line1;
      mapTooltip.appendChild(d1);
    }
    if (line2) {
      const d2 = document.createElement("div");
      d2.textContent = line2;
      mapTooltip.appendChild(d2);
    }
    mapTooltip.hidden = false;
    const x = Math.min(wrap.width - 240, Math.max(8, ev.clientX - wrap.left + 14));
    const y = Math.min(wrap.height - 64, Math.max(8, ev.clientY - wrap.top - 10));
    mapTooltip.style.left = `${x}px`;
    mapTooltip.style.top = `${y}px`;
  }
  function hideMapTooltip() {
    if (mapTooltip) mapTooltip.hidden = true;
  }

  function renderNeighborhoodMap(groups) {
    const lmLayer = document.getElementById("mapLandmarksLayer");
    const walkLayer = document.getElementById("mapWalkNodesLayer");
    if (!lmLayer || !walkLayer) return;
    lmLayer.innerHTML = "";
    walkLayer.innerHTML = "";

    const byKey = new Map(groups.map((g) => [g.key, g]));
    const landmarks = [
      { key: "home",      label: "Home",      sub: "Tricks & TP", x: 32,  y: 162, w: 120, h: 66, fill: "#f7ecd5", accent: "#c78b36" },
      { key: "disc",      label: "Disc Park", sub: "GP_Park1",    x: 365, y: 132, w: 130, h: 62, fill: "#e6eef9", accent: "#5276b0" },
      { key: "agility",   label: "Agility",   sub: "GP_Arena1",   x: 258, y: 218, w: 130, h: 62, fill: "#eaf7e2", accent: "#569630" },
      { key: "obedience", label: "Obedience", sub: "GP_theater1", x: 465, y: 222, w: 132, h: 62, fill: "#fae9e9", accent: "#ba4e4e" },
      { key: "shop",      label: "Supplies",  sub: "Pet Shop",    x: 196, y: 132, w: 124, h: 62, fill: "#e4f5fb", accent: "#3996b5" },
    ];

    for (const lm of landmarks) {
      const grp = byKey.get(lm.key);
      if (!grp) continue;
      let done = 0, open = 0, hinted = 0;
      for (const loc of grp.items) {
        const chk = isLocationChecked(loc);
        const h = getHintForLocation(loc);
        if (chk) done++;
        else {
          if (loc.reachable) open++;
          if (h) hinted++;
        }
      }
      const total = grp.items.length;
      const badgeColor = done === total ? "#49a7c7" : (hinted > 0 ? "#e8a820" : (open > 0 ? "#5da330" : "#9c9c92"));

      const g = svgEl("g", { class: `map-landmark${activeRegion === lm.key ? " is-selected" : ""}` });
      g.appendChild(svgEl("rect", {
        class: "lm-frame", x: lm.x, y: lm.y, width: lm.w, height: lm.h, rx: 8,
        fill: lm.fill, stroke: lm.accent, "stroke-width": 2
      }));
      g.appendChild(svgEl("rect", {
        x: lm.x, y: lm.y, width: lm.w, height: 18, rx: 7, fill: lm.accent
      }));
      const tTitle = svgEl("text", {
        x: lm.x + 8, y: lm.y + 13, fill: "#ffffff", "font-size": 11.5, "font-weight": 800, "font-family": "var(--font-ui)"
      });
      tTitle.textContent = lm.label;
      g.appendChild(tTitle);

      const tSub = svgEl("text", {
        x: lm.x + 8, y: lm.y + 35, fill: "#4a4a42", "font-size": 10.5, "font-weight": 600, "font-family": "var(--font-ui)"
      });
      tSub.textContent = lm.sub;
      g.appendChild(tSub);

      // Status pill inside landmark
      g.appendChild(svgEl("rect", {
        x: lm.x + 8, y: lm.y + 42, width: lm.w - 16, height: 17, rx: 4, fill: badgeColor
      }));
      const tStat = svgEl("text", {
        x: lm.x + lm.w / 2, y: lm.y + 54, fill: "#ffffff", "text-anchor": "middle",
        "font-size": 10.5, "font-weight": 800, "font-family": "var(--font-mono)"
      });
      tStat.textContent = done === total ? `DONE ${done}/${total}` : `${open} OPEN · ${done}/${total}`;
      g.appendChild(tStat);

      g.addEventListener("click", () => {
        activeRegion = (activeRegion === lm.key) ? "all" : lm.key;
        playTap(680);
        renderTracker();
      });
      g.addEventListener("mousemove", (ev) => {
        showMapTooltip(ev, `${lm.label} (${done}/${total} checked)`,
          `${open} in logic${hinted ? ` · ${hinted} hinted` : ""}`,
          "Click to filter checks in this area");
      });
      g.addEventListener("mouseleave", hideMapTooltip);
      lmLayer.appendChild(g);
    }

    // Render 15 individual Walk Present (?) nodes along the park trail
    const walkGrp = byKey.get("walk");
    if (walkGrp) {
      walkGrp.items.forEach((loc, i) => {
        const [cx, cy] = WALK_NODE_COORDS[i] || [400, 74];
        const chk = isLocationChecked(loc);
        const hint = getHintForLocation(loc);
        const fill = chk ? "#49a7c7" : (hint ? "#e8a820" : (loc.reachable ? "#5da330" : "#a8a89e"));
        const stroke = chk ? "#22657d" : (hint ? "#9c6b08" : (loc.reachable ? "#2f6312" : "#707068"));

        const ng = svgEl("g", { class: "map-walk-node" });
        ng.appendChild(svgEl("circle", { cx, cy, r: 12.5, fill, stroke, "stroke-width": 2 }));
        const txt = svgEl("text", {
          x: cx, y: cy + 4, fill: "#ffffff", "text-anchor": "middle",
          "font-size": 10, "font-weight": 800, "font-family": "var(--font-mono)"
        });
        txt.textContent = chk ? "✓" : String(i + 1);
        ng.appendChild(txt);

        ng.addEventListener("click", () => {
          if (!liveConnected) {
            if (checkedSet.has(loc.id)) checkedSet.delete(loc.id);
            else checkedSet.add(loc.id);
            persist();
            playTap(checkedSet.has(loc.id) ? 820 : 500);
          } else {
            activeRegion = (activeRegion === "walk") ? "all" : "walk";
            playTap(680);
          }
          renderTracker();
        });
        ng.addEventListener("mousemove", (ev) => {
          const reward = getRewardText(loc, chk, hint);
          const statusLine = chk ? "Checked" : (hint ? "Hinted!" : (loc.reachable ? "Open (In Logic)" : loc.req));
          showMapTooltip(ev, loc.id, statusLine, reward || (liveConnected ? "Click to filter Walk Presents" : "Click to toggle check"));
        });
        ng.addEventListener("mouseleave", hideMapTooltip);
        walkLayer.appendChild(ng);
      });
    }

    const regionNames = {
      all: "(All Regions)",
      home: "(Home)",
      disc: "(Disc Park)",
      agility: "(Agility Arena)",
      obedience: "(Obedience Theater)",
      shop: "(Supplies Shop)",
      walk: "(Neighborhood Walk)"
    };
    const rLabel = document.getElementById("mapActiveRegionLabel");
    if (rLabel) rLabel.textContent = regionNames[activeRegion] || "(All Regions)";
    const resetBtn = document.getElementById("mapResetRegionBtn");
    if (resetBtn) resetBtn.hidden = (activeRegion === "all");
  }

  function renderHintsDrawer() {
    const panel = document.getElementById("liveHintsPanel");
    const list = document.getElementById("liveHintsList");
    const count = document.getElementById("liveHintsCount");
    if (!panel || !list) return;
    if (!liveConnected || !roomTracker || roomTracker.hints.length === 0) {
      panel.hidden = true;
      return;
    }
    panel.hidden = false;
    const unfound = roomTracker.hints.filter((h) => !h.found).length;
    count.textContent = `${unfound} open · ${roomTracker.hints.length} total`;
    list.innerHTML = "";
    for (const h of roomTracker.hints) {
      const li = document.createElement("li");
      if (h.found) li.className = "is-found";
      const left = document.createElement("span");
      left.textContent = `${h.receiverName}'s ${h.itemName} is at ${h.locName} (${h.finderName})`;
      const right = document.createElement("strong");
      right.textContent = h.found ? "FOUND" : "HINT";
      li.append(left, right);
      list.appendChild(li);
    }
  }

  function renderTracker() {
    const st = getActiveItems();
    document.getElementById("cnt-disc").textContent = st.disc;
    document.getElementById("cnt-agility").textContent = st.agility;
    document.getElementById("cnt-obedience").textContent = st.obedience;
    document.getElementById("cnt-flying_disc").textContent = st.flying_disc ? "Yes" : "No";
    document.getElementById("cnt-trick_book").textContent = st.trick_book;

    const groups = buildLocationGroups();
    const allLocs = groups.flatMap((g) => g.items);
    const totalChecked = allLocs.filter((l) => isLocationChecked(l)).length;
    const totalReachable = allLocs.filter((l) => l.reachable && !isLocationChecked(l)).length;

    document.getElementById("topCheckedCount").textContent = totalChecked;
    document.getElementById("trackerStats").textContent = `${totalChecked}/${allLocs.length} checked · ${totalReachable} open`;
    document.getElementById("goalProgressFill").style.width = `${allLocs.length ? Math.round((totalChecked / allLocs.length) * 100) : 0}%`;

    const c = getEffectiveConfig();
    const goalOk = isGoalReachable(groups);
    const banner = document.getElementById("goalBanner");
    banner.classList.toggle("is-complete", goalOk);
    const goalNames = {
      championship_sweep: "Championship Sweep (All 3 Championship Golds)",
      trainer_points: `Master Trainer (${c.tpGoal} Trainer Points)`,
      trophy_hunt: `Trophy Collector (${c.trophies} Gold Trophies)`
    };
    document.getElementById("goalBannerText").textContent = goalOk
      ? `Goal In Logic! ${goalNames[c.goal]} is now completable!`
      : `Goal: ${goalNames[c.goal]}`;

    renderNeighborhoodMap(groups);
    renderHintsDrawer();

    const container = document.getElementById("locationGroups");
    container.innerHTML = "";
    const q = searchQuery.trim().toLowerCase();

    for (const grp of groups) {
      if (activeRegion !== "all" && grp.key !== activeRegion) continue;

      const filtered = grp.items.filter((loc) => {
        const isChk = isLocationChecked(loc);
        const hint = getHintForLocation(loc);
        if (activeFilter === "reachable" && !(loc.reachable && !isChk)) return false;
        if (activeFilter === "hinted" && !hint) return false;
        if (activeFilter === "checked" && !isChk) return false;
        if (activeFilter === "locked" && !(!loc.reachable && !isChk)) return false;
        if (q) {
          const reward = getRewardText(loc, isChk, hint).toLowerCase();
          if (!loc.id.toLowerCase().includes(q) && !reward.includes(q) && !loc.req.toLowerCase().includes(q)) {
            return false;
          }
        }
        return true;
      });
      if (filtered.length === 0) continue;

      const sec = document.createElement("section");
      sec.className = "loc-group";

      const head = document.createElement("div");
      head.className = "loc-group-head";
      const h3 = document.createElement("h3");
      h3.textContent = grp.title;
      const doneInGrp = grp.items.filter((x) => isLocationChecked(x)).length;
      const cnt = document.createElement("span");
      cnt.className = "loc-group-count";
      cnt.textContent = `${doneInGrp}/${grp.items.length} checked`;
      head.append(h3, cnt);

      const grid = document.createElement("div");
      grid.className = "loc-grid";

      for (const loc of filtered) {
        const isChk = isLocationChecked(loc);
        const hint = getHintForLocation(loc);
        const reward = getRewardText(loc, isChk, hint);

        const btn = document.createElement("button");
        btn.type = "button";
        const stateCls = isChk ? "is-checked" : (hint ? "is-hinted" : (loc.reachable ? "is-reachable" : "is-locked"));
        btn.className = `loc-btn ${stateCls}`;

        const main = document.createElement("span");
        main.className = "loc-main";
        const label = document.createElement("span");
        label.className = "loc-name";
        label.textContent = loc.id;
        main.appendChild(label);

        const subText = reward || (!isChk && !loc.reachable ? loc.req : "");
        if (subText) {
          const sub = document.createElement("span");
          sub.className = "loc-sub";
          sub.textContent = subText;
          main.appendChild(sub);
        }

        const badge = document.createElement("span");
        badge.className = "loc-badge";
        badge.textContent = isChk ? "DONE" : (hint ? "HINT" : (loc.reachable ? "OPEN" : "LOCK"));
        btn.append(main, badge);

        btn.addEventListener("click", () => {
          if (liveConnected) return;
          if (checkedSet.has(loc.id)) checkedSet.delete(loc.id);
          else checkedSet.add(loc.id);
          persist();
          playTap(checkedSet.has(loc.id) ? 820 : 500);
          renderTracker();
        });
        grid.appendChild(btn);
      }

      sec.append(head, grid);
      container.appendChild(sec);
    }
  }

  // Item buttons (manual override when not live-connected)
  document.querySelectorAll(".nd-item-btn[data-item]").forEach((btn) => {
    btn.addEventListener("click", () => {
      if (liveConnected && roomTracker && roomTracker.itemsHandling !== 0) return;
      const k = btn.dataset.item;
      const max = k === "flying_disc" ? 1 : (k === "trick_book" ? 2 : 4);
      saved.items[k] = (saved.items[k] + 1) % (max + 1);
      persist();
      playTap(720 + saved.items[k] * 45);
      renderTracker();
    });
  });

  document.querySelectorAll(".nd-seg[data-filter]").forEach((btn) => {
    btn.addEventListener("click", () => {
      activeFilter = btn.dataset.filter;
      document.querySelectorAll(".nd-seg[data-filter]").forEach((b) => b.classList.toggle("is-active", b === btn));
      playTap(600);
      renderTracker();
    });
  });

  const searchInput = document.getElementById("trackerSearch");
  if (searchInput) {
    searchInput.addEventListener("input", () => {
      searchQuery = searchInput.value;
      renderTracker();
    });
  }

  const resetRegionBtn = document.getElementById("mapResetRegionBtn");
  if (resetRegionBtn) {
    resetRegionBtn.addEventListener("click", () => {
      activeRegion = "all";
      playTap(560);
      renderTracker();
    });
  }

  document.getElementById("resetTracker").addEventListener("click", () => {
    Object.keys(saved.items).forEach((k) => { saved.items[k] = 0; });
    checkedSet.clear();
    activeRegion = "all";
    persist();
    playTap(420);
    renderTracker();
  });

  // Live Archipelago WebSocket Connection Wiring
  const liveForm = document.getElementById("liveConnectForm");
  const liveAddressInput = document.getElementById("liveAddress");
  const liveSlotInput = document.getElementById("liveSlot");
  const livePasswordInput = document.getElementById("livePassword");
  const liveConnectBtn = document.getElementById("liveConnectBtn");
  const liveDisconnectBtn = document.getElementById("liveDisconnectBtn");
  const liveStatusPill = document.getElementById("liveStatusPill");
  const liveStatusText = document.getElementById("liveStatusText");

  if (liveAddressInput && saved.liveAddress) liveAddressInput.value = saved.liveAddress;
  if (liveSlotInput && saved.liveSlot) liveSlotInput.value = saved.liveSlot;

  function updateLiveStatus(state, message) {
    liveConnected = (state === "connected");
    if (liveStatusText) liveStatusText.textContent = message;
    if (liveStatusPill) {
      liveStatusPill.className = "nd-live-pill";
      if (state === "connected") {
        liveStatusPill.classList.add("is-connected");
        liveStatusPill.textContent = "LIVE";
      } else if (state === "connecting" || state === "retrying") {
        liveStatusPill.classList.add("is-connecting");
        liveStatusPill.textContent = state === "retrying" ? "RETRYING" : "CONNECTING";
      } else if (state === "error") {
        liveStatusPill.classList.add("is-error");
        liveStatusPill.textContent = "ERROR";
      } else {
        liveStatusPill.classList.add("is-idle");
        liveStatusPill.textContent = "Manual Mode";
      }
    }
    if (liveConnectBtn) liveConnectBtn.hidden = (state === "connected" || state === "connecting" || state === "retrying");
    if (liveDisconnectBtn) liveDisconnectBtn.hidden = !(state === "connected" || state === "connecting" || state === "retrying");
    renderTracker();
  }

  if (window.NintendogsTracker && liveForm) {
    roomTracker = new window.NintendogsTracker.NintendogsRoomTracker({
      onChange: () => renderTracker(),
      onStatus: (state, msg) => updateLiveStatus(state, msg)
    });

    liveForm.addEventListener("submit", (e) => {
      e.preventDefault();
      const addr = liveAddressInput.value.trim();
      const slot = liveSlotInput.value.trim();
      const pass = livePasswordInput.value;
      saved.liveAddress = addr;
      saved.liveSlot = slot;
      persist();
      try {
        roomTracker.connect(addr, slot, pass);
        playTap(760);
      } catch (err) {
        updateLiveStatus("error", err.message || "Invalid connection settings.");
      }
    });

    liveDisconnectBtn.addEventListener("click", () => {
      roomTracker.disconnect(true);
      playTap(440);
    });
  }

  // Spoiler.txt Upload & Multiworld Player Selector
  const spoilerInput = document.getElementById("spoilerFileInput");
  const spoilerSelect = document.getElementById("spoilerPlayerSelect");
  const spoilerRevealWrap = document.getElementById("spoilerRevealWrap");
  const spoilerRevealToggle = document.getElementById("spoilerRevealToggle");

  if (spoilerInput && window.NintendogsTracker) {
    spoilerInput.addEventListener("change", async () => {
      const file = spoilerInput.files && spoilerInput.files[0];
      if (!file) return;
      try {
        const text = await file.text();
        spoilerData = window.NintendogsTracker.parseSpoilerLog(text);
        spoilerSelect.innerHTML = "";
        for (const p of spoilerData.players) {
          const opt = document.createElement("option");
          opt.value = p;
          opt.textContent = p;
          spoilerSelect.appendChild(opt);
        }
        // Auto-select matching live slot if present
        const preferred = (liveSlotInput && liveSlotInput.value.trim()) || "";
        spoilerPlayer = spoilerData.players.includes(preferred) ? preferred : spoilerData.players[0];
        spoilerSelect.value = spoilerPlayer;
        spoilerSelect.hidden = spoilerData.players.length <= 1;
        spoilerRevealWrap.hidden = false;
        if (liveStatusText && !liveConnected) {
          liveStatusText.textContent = `Loaded Spoiler.txt (${spoilerData.players.length} player${spoilerData.players.length > 1 ? "s" : ""}) · Checked items will reveal their rewards.`;
        }
        playTap(820);
        renderTracker();
      } catch (err) {
        if (liveStatusText) liveStatusText.textContent = err.message || "Failed to parse Spoiler.txt.";
      }
    });

    spoilerSelect.addEventListener("change", () => {
      spoilerPlayer = spoilerSelect.value;
      renderTracker();
    });

    spoilerRevealToggle.addEventListener("change", () => {
      spoilerRevealUnfound = spoilerRevealToggle.checked;
      renderTracker();
    });
  }

  // Fetch latest GitHub Release assets dynamically
  async function loadLatestRelease() {
    try {
      const res = await fetch(REPO_API, { headers: { Accept: "application/vnd.github+json" } });
      if (!res.ok) return;
      const rel = await res.json();
      if (rel.tag_name) {
        document.getElementById("latestVersionTag").textContent = rel.tag_name;
        document.getElementById("dlVersionHeading").textContent = rel.tag_name;
      }
      const assets = Array.isArray(rel.assets) ? rel.assets : [];
      const findUrl = (substr) => {
        const a = assets.find((x) => x.name && x.name.includes(substr));
        return a ? a.browser_download_url : (rel.html_url || RELEASES_FALLBACK);
      };
      document.getElementById("dlWinAp").href = findUrl("ap-win64.zip");
      document.getElementById("dlWinVanilla").href = findUrl("vanilla-win64.zip");
      document.getElementById("dlLinuxAp").href = findUrl("ap-linux-x64.zip");
      document.getElementById("dlMacAp").href = findUrl("ap-macos-arm64.zip");
      document.getElementById("dlApworld").href = findUrl("nintendogs.apworld");
    } catch (_) {}
  }

  // Init
  const initialHash = window.location.hash.replace(/^#/, "");
  activateTab(initialHash || "setup", true);
  refreshYaml();
  loadLatestRelease();
})();
