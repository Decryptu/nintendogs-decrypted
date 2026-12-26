const state = { disc: 0, agility: 0, obedience: 0, flying_disc: 0, trick_book: 0 };

const CONTEST_TYPES = ["Disc", "Agility", "Obedience"];
const CONTEST_CLASSES = ["Beginner", "Open", "Expert", "Master", "Championship"];
const TRICK_NAMES = ["Call Dog", "Sit", "Shake", "Lie Down", "Roll Over", "Spin", "Jump", "Speak", "Play Dead", "Beg"];
const TP_MILESTONES = [1000, 2000, 4000, 8000, 14000, 20000];
const SHOP_MILESTONES = [
  "First Toy Purchase", "First Accessory Purchase", "First Record Purchase",
  "Gourmet Food Restock", "First Interior Renovation", "VIP Kennel Member"
];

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

function buildYaml() {
  const rawName = document.getElementById("slotName").value.trim() || "Trainer1";
  const name = yamlScalar(rawName);
  const edition = document.getElementById("edition").value;
  const goal = document.getElementById("goal").value;
  const trophies = clampInt(document.getElementById("requiredTrophies").value, 3, 15, 10);
  const tpGoal = clampInt(document.getElementById("trainerPointsGoal").value, 2000, 20000, 14000);
  const trap = clampInt(document.getElementById("trapChance").value, 0, 50, 10);
  const walk = document.getElementById("walkBoxes").checked;
  const tricks = document.getElementById("trickMastery").checked;

  return `name: ${name}
game: Nintendogs
requires:
  version: 0.5.0

Nintendogs:
  goal: ${goal}
  required_trophies: ${trophies}
  trainer_points_goal: ${tpGoal}
  include_walk_boxes: ${walk}
  include_trick_mastery: ${tricks}
  trap_chance: ${trap}
  edition: ${edition}
`;
}

function refreshYaml() {
  document.getElementById("yamlPreview").textContent = buildYaml();
}

function renderTracker() {
  document.getElementById("cnt-disc").textContent = state.disc;
  document.getElementById("cnt-agility").textContent = state.agility;
  document.getElementById("cnt-obedience").textContent = state.obedience;
  document.getElementById("cnt-flying_disc").textContent = state.flying_disc ? "Yes" : "No";
  document.getElementById("cnt-trick_book").textContent = state.trick_book;

  const list = document.getElementById("locationList");
  list.innerHTML = "";
  const addLoc = (label, ok) => {
    const el = document.createElement("div");
    el.className = `loc-item ${ok ? "reachable" : "locked"}`;
    el.textContent = label;
    list.appendChild(el);
  };

  for (const ctype of CONTEST_TYPES) {
    const key = ctype.toLowerCase();
    for (let i = 0; i < CONTEST_CLASSES.length; ++i) {
      const ok = i === 0 || (state[key] >= i && (ctype !== "Disc" || state.flying_disc >= 1));
      addLoc(`${ctype} ${CONTEST_CLASSES[i]} Gold`, ok);
    }
  }
  const permits = state.disc + state.agility + state.obedience;
  const totalProg = permits + state.trick_book;
  for (let i = 1; i <= 15; ++i) {
    const ok = i <= 5 || totalProg >= (i <= 10 ? 1 : 2);
    addLoc(`Walk Present #${i}`, ok);
  }
  for (let i = 0; i < TRICK_NAMES.length; ++i) {
    addLoc(`Master Trick: ${TRICK_NAMES[i]}`, i < 5 || state.trick_book >= 1);
  }
  for (const tp of TP_MILESTONES) {
    const ok = tp <= 2000 || (tp <= 4000 && permits >= 2) || (tp <= 8000 && permits >= 4) || (tp <= 14000 && permits >= 6) || permits >= 9;
    addLoc(`Trainer Points: ${tp}`, ok);
  }
  for (const shop of SHOP_MILESTONES) {
    addLoc(shop, true);
  }
}

document.querySelectorAll("#slotName,#edition,#goal,#requiredTrophies,#trainerPointsGoal,#trapChance,#walkBoxes,#trickMastery")
  .forEach(el => {
    el.addEventListener("input", refreshYaml);
    el.addEventListener("change", refreshYaml);
  });

document.getElementById("downloadYaml").addEventListener("click", () => {
  const blob = new Blob([buildYaml()], { type: "text/yaml" });
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = "Nintendogs.yaml";
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
});

document.querySelectorAll(".pill[data-item]").forEach(btn => {
  btn.addEventListener("click", () => {
    const k = btn.dataset.item;
    const max = k === "flying_disc" ? 1 : (k === "trick_book" ? 2 : 4);
    state[k] = (state[k] + 1) % (max + 1);
    renderTracker();
  });
});

document.getElementById("resetTracker").addEventListener("click", () => {
  Object.keys(state).forEach(k => state[k] = 0);
  renderTracker();
});

refreshYaml();
renderTracker();
