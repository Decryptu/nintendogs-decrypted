(() => {
  "use strict";

  const STORAGE_KEY = "nintendogs_decrypted_hub_v2";
  const REPO_API = "https://api.github.com/repos/Decryptu/nintendogs-decrypted/releases/latest";
  const RELEASES_FALLBACK = "https://github.com/Decryptu/nintendogs-decrypted/releases/latest";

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

  // Persistent state
  let saved = {
    items: { disc: 0, agility: 0, obedience: 0, flying_disc: 0, trick_book: 0 },
    checked: [],
    checklist: {},
    sound: false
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
      }
    }
  } catch (_) {}

  const checkedSet = new Set(saved.checked);
  let activeFilter = "all";
  let audioCtx = null;

  function persist() {
    try {
      saved.checked = Array.from(checkedSet);
      localStorage.setItem(STORAGE_KEY, JSON.stringify(saved));
    } catch (_) {}
  }

  // Gentle synthesized DS-style soft tap chime (no external audio assets)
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

  tabs.forEach((btn) => {
    btn.addEventListener("click", () => activateTab(btn.dataset.tab));
  });
  document.querySelectorAll("[data-jump]").forEach((link) => {
    link.addEventListener("click", (e) => {
      e.preventDefault();
      activateTab(link.dataset.jump);
    });
  });

  // Keyboard shortcuts (1-5 tabs, M sound) when not typing in an input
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

  // Copy buttons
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
    if (/[:#\[\]{},&*!?|>'\"%@`\n\r]/.test(s)) {
      return JSON.stringify(s);
    }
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
      setTimeout(() => { btn.textContent = "Copy YAML"; }, 1200);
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

  // Tracker logic (mirrors apworld/nintendogs/rules.py exactly)
  function buildLocationGroups() {
    const st = saved.items;
    const permits = st.disc + st.agility + st.obedience;
    const totalProg = permits + st.trick_book;

    const contests = [];
    for (const ctype of CONTEST_TYPES) {
      const key = ctype.toLowerCase();
      for (let i = 0; i < CONTEST_CLASSES.length; ++i) {
        const ok = i === 0 || (st[key] >= i && (ctype !== "Disc" || st.flying_disc >= 1));
        contests.push({ id: `${ctype} ${CONTEST_CLASSES[i]} Gold`, reachable: ok });
      }
    }

    const walks = [];
    for (let i = 1; i <= 15; ++i) {
      const ok = i <= 5 || totalProg >= (i <= 10 ? 1 : 2);
      walks.push({ id: `Walk Present #${i}`, reachable: ok });
    }

    const tricks = TRICK_NAMES.map((t, idx) => ({
      id: `Master Trick: ${t}`,
      reachable: idx < 5 || st.trick_book >= 1
    }));

    const tps = TP_MILESTONES.map((tp) => {
      const ok =
        tp <= 2000 ||
        (tp <= 4000 && permits >= 2) ||
        (tp <= 8000 && permits >= 4) ||
        (tp <= 14000 && permits >= 6) ||
        permits >= 9;
      return { id: `Trainer Points: ${tp}`, reachable: ok };
    });

    const shops = SHOP_MILESTONES.map((s) => ({ id: s, reachable: true }));

    return [
      { title: "Contests (15)", items: contests },
      { title: "Neighborhood Walks (15)", items: walks },
      { title: "Trick Mastery (10)", items: tricks },
      { title: "Trainer Point Milestones (6)", items: tps },
      { title: "Supply Shop Milestones (6)", items: shops }
    ];
  }

  function isGoalReachable(groups) {
    const c = getYamlConfig();
    const contestItems = groups[0].items;
    const tpItems = groups[3].items;

    if (c.goal === "championship_sweep") {
      return ["Disc Championship Gold", "Agility Championship Gold", "Obedience Championship Gold"]
        .every((name) => contestItems.find((x) => x.id === name)?.reachable);
    }
    if (c.goal === "trainer_points") {
      const target = TP_MILESTONES.find((v) => v >= c.tpGoal) || TP_MILESTONES[TP_MILESTONES.length - 1];
      return Boolean(tpItems.find((x) => x.id === `Trainer Points: ${target}`)?.reachable);
    }
    const reachableGold = contestItems.filter((x) => x.reachable).length;
    return reachableGold >= c.trophies;
  }

  function renderTracker() {
    const st = saved.items;
    document.getElementById("cnt-disc").textContent = st.disc;
    document.getElementById("cnt-agility").textContent = st.agility;
    document.getElementById("cnt-obedience").textContent = st.obedience;
    document.getElementById("cnt-flying_disc").textContent = st.flying_disc ? "Yes" : "No";
    document.getElementById("cnt-trick_book").textContent = st.trick_book;

    const groups = buildLocationGroups();
    const allLocs = groups.flatMap((g) => g.items);
    const totalChecked = allLocs.filter((l) => checkedSet.has(l.id)).length;
    const totalReachable = allLocs.filter((l) => l.reachable && !checkedSet.has(l.id)).length;

    document.getElementById("topCheckedCount").textContent = totalChecked;
    document.getElementById("trackerStats").textContent = `${totalChecked} checked · ${totalReachable} open`;
    document.getElementById("goalProgressFill").style.width = `${Math.round((totalChecked / allLocs.length) * 100)}%`;

    const c = getYamlConfig();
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

    const container = document.getElementById("locationGroups");
    container.innerHTML = "";

    for (const grp of groups) {
      const filtered = grp.items.filter((loc) => {
        const isChk = checkedSet.has(loc.id);
        if (activeFilter === "reachable") return loc.reachable && !isChk;
        if (activeFilter === "checked") return isChk;
        if (activeFilter === "locked") return !loc.reachable && !isChk;
        return true;
      });
      if (filtered.length === 0) continue;

      const sec = document.createElement("section");
      sec.className = "loc-group";

      const head = document.createElement("div");
      head.className = "loc-group-head";
      const h3 = document.createElement("h3");
      h3.textContent = grp.title;
      const doneInGrp = grp.items.filter((x) => checkedSet.has(x.id)).length;
      const cnt = document.createElement("span");
      cnt.className = "loc-group-count";
      cnt.textContent = `${doneInGrp}/${grp.items.length} checked`;
      head.append(h3, cnt);

      const grid = document.createElement("div");
      grid.className = "loc-grid";

      for (const loc of filtered) {
        const isChk = checkedSet.has(loc.id);
        const btn = document.createElement("button");
        btn.type = "button";
        btn.className = `loc-btn ${isChk ? "is-checked" : (loc.reachable ? "is-reachable" : "is-locked")}`;
        const label = document.createElement("span");
        label.textContent = loc.id;
        const badge = document.createElement("span");
        badge.className = "loc-badge";
        badge.textContent = isChk ? "DONE" : (loc.reachable ? "OPEN" : "LOCK");
        btn.append(label, badge);
        btn.addEventListener("click", () => {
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

  document.querySelectorAll(".nd-item-btn[data-item]").forEach((btn) => {
    btn.addEventListener("click", () => {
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

  document.getElementById("resetTracker").addEventListener("click", () => {
    Object.keys(saved.items).forEach((k) => { saved.items[k] = 0; });
    checkedSet.clear();
    persist();
    playTap(420);
    renderTracker();
  });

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
