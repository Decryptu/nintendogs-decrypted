(() => {
  "use strict";

  const DEFAULT_PORT = 38281;
  const RETRY_DELAYS = [2, 5, 10, 20, 30];

  const REFUSALS = {
    InvalidSlot: "No player with that slot name is in this room (slot names are case-sensitive).",
    InvalidGame: "That slot is not a Nintendogs slot.",
    IncompatibleVersion: "This room runs an Archipelago version the tracker cannot follow.",
    InvalidPassword: "The room password is incorrect.",
    InvalidItemsHandling: "The room refused items_handling; retrying read-only.",
  };

  function isLocalHost(host) {
    return /^(localhost|127\.\d+\.\d+\.\d+|\[::1\])$/i.test(host);
  }

  function parseRoomAddress(address, securePage) {
    let text = String(address || "").trim().replace(/^\/connect\s+/i, "").replace(/\/+$/, "");
    if (!text) throw new Error("Enter the room address, e.g. archipelago.gg:38281.");

    let extractedSlot = "";
    let extractedPassword = "";

    if (/^archipelago:\/\//i.test(text)) {
      const u = new URL(text.replace(/^archipelago:\/\//i, "ws://"));
      extractedSlot = decodeURIComponent(u.username || "");
      extractedPassword = decodeURIComponent(u.password || "");
      const port = u.port || DEFAULT_PORT;
      const host = `${u.hostname}:${port}`;
      const urls = (securePage && !isLocalHost(u.hostname)) ? [`wss://${host}/`] : [`wss://${host}/`, `ws://${host}/`];
      return { urls, extractedSlot, extractedPassword };
    }

    if (/^wss?:\/\//i.test(text)) {
      const u = new URL(text);
      return { urls: [u.href], extractedSlot: "", extractedPassword: "" };
    }

    if (/^[a-z][a-z0-9+.-]*:\/\//i.test(text)) {
      throw new Error("Enter a room address like archipelago.gg:38281 or wss://host:port.");
    }

    const u = new URL(`ws://${text}`);
    if (!u.hostname) throw new Error("Invalid room address.");
    const port = u.port || DEFAULT_PORT;
    const host = `${u.hostname}:${port}`;
    const urls = (securePage && !isLocalHost(u.hostname)) ? [`wss://${host}/`] : [`wss://${host}/`, `ws://${host}/`];
    return { urls, extractedSlot: "", extractedPassword: "" };
  }

  function newestVersion(a, b) {
    for (const k of ["major", "minor", "build"]) {
      const av = a?.[k] ?? 0;
      const bv = b?.[k] ?? 0;
      if (av !== bv) return av > bv ? a : b;
    }
    return a;
  }

  function makeUuid() {
    if (window.crypto && typeof window.crypto.randomUUID === "function") {
      return window.crypto.randomUUID();
    }
    return Array.from({ length: 32 }, () => Math.floor(Math.random() * 16).toString(16)).join("");
  }

  /**
   * Read-only Archipelago WebSocket session tracker for Nintendogs.
   * Never sends LocationChecks or StatusUpdate.
   * Receives Connected (slot_data, players, checked_locations), ReceivedItems,
   * DataPackage, LocationInfo (scouted rewards), RoomUpdate, and Hints DataStorage.
   */
  class NintendogsRoomTracker {
    constructor({ onChange, onStatus }) {
      this.game = "Nintendogs";
      this.onChange = onChange;
      this.onStatus = onStatus;
      this.socket = null;
      this.stopped = true;
      this.retryTimer = null;
      this.reset();
    }

    reset() {
      this.checkedIds = new Set();
      this.activeLocationIds = new Set();
      this.receivedCounts = { disc: 0, agility: 0, obedience: 0, flying_disc: 0, trick_book: 0 };
      this.lastReceivedIndex = 0;
      this.scouted = new Map(); // locId -> { itemName, playerName, isForeign, flags }
      this.hints = [];          // [{ locId, locName, itemName, finderName, receiverName, found, flags }]
      this.players = new Map(); // slot -> alias || name
      this.slotGames = new Map();
      this.gameItemNames = new Map(); // game -> Map<id, name>
      this.gameLocNames = new Map();  // game -> Map<id, name>
      this.slotData = {};
      this.ownSlot = 0;
      this.team = 0;
      this.seedName = "";
      this.itemsHandling = 7;
      this.serverVersion = { major: 0, minor: 5, build: 0, class: "Version" };
    }

    connect(address, slot, password) {
      this.disconnect(false);
      const parsed = parseRoomAddress(address, window.location.protocol === "https:");
      this.urls = parsed.urls;
      this.slot = (slot || parsed.extractedSlot || "").trim();
      if (!this.slot) throw new Error("Enter your slot name.");
      this.password = password || parsed.extractedPassword || "";
      this.stopped = false;
      this.attempt = 0;
      this.everConnected = false;
      this.liveUrl = "";
      this.reset();
      this.open(0);
    }

    disconnect(report = true) {
      this.stopped = true;
      clearTimeout(this.retryTimer);
      const ws = this.socket;
      this.socket = null;
      if (ws) {
        ws.onopen = ws.onmessage = ws.onerror = ws.onclose = null;
        try { ws.close(); } catch (_) {}
      }
      if (report) this.onStatus("closed", "Disconnected · Manual mode");
    }

    open(index) {
      const url = this.urls[index];
      let hostLabel = url;
      try { hostLabel = new URL(url).host; } catch (_) {}
      this.onStatus("connecting", `Connecting to ${hostLabel}…`);
      let opened = false;
      let ws;
      try {
        ws = new WebSocket(url);
      } catch (_) {
        this.failed(index, false);
        return;
      }
      this.socket = ws;
      ws.onopen = () => { opened = true; };
      ws.onmessage = (ev) => {
        let packets;
        try { packets = JSON.parse(ev.data); } catch (_) { return; }
        if (!Array.isArray(packets)) return;
        for (const pkt of packets) {
          if (this.socket !== ws) return;
          this.receive(pkt);
        }
      };
      ws.onerror = () => {};
      ws.onclose = () => {
        if (this.socket !== ws) return;
        this.socket = null;
        this.failed(index, opened);
      };
    }

    failed(index, opened) {
      if (this.stopped) return;
      if (!opened && !this.everConnected && index + 1 < this.urls.length) {
        this.open(index + 1);
        return;
      }
      if (!this.everConnected) {
        this.stopped = true;
        this.onStatus(
          "error",
          opened
            ? "The room closed the connection."
            : "Could not reach the room. Check host:port and verify the room is online."
        );
        return;
      }
      const delay = RETRY_DELAYS[Math.min(this.attempt++, RETRY_DELAYS.length - 1)];
      this.onStatus("retrying", `Connection lost. Reconnecting in ${delay}s…`);
      this.retryTimer = setTimeout(() => {
        if (!this.stopped) this.open(Math.max(0, this.urls.indexOf(this.liveUrl)));
      }, delay * 1000);
    }

    send(packet) {
      if (this.socket && this.socket.readyState === WebSocket.OPEN) {
        this.socket.send(JSON.stringify([packet]));
      }
    }

    receive(pkt) {
      switch (pkt?.cmd) {
        case "RoomInfo": return this.onRoomInfo(pkt);
        case "Connected": return this.onConnected(pkt);
        case "ConnectionRefused": return this.onRefused(pkt);
        case "DataPackage": return this.onDataPackage(pkt);
        case "LocationInfo": return this.onLocationInfo(pkt);
        case "ReceivedItems": return this.onReceivedItems(pkt);
        case "RoomUpdate": return this.onRoomUpdate(pkt);
        case "Retrieved": return this.onRetrieved(pkt);
        case "SetReply": return this.onSetReply(pkt);
        default: return;
      }
    }

    onRoomInfo(pkt) {
      this.seedName = String(pkt.seed_name || "");
      if (pkt.version) this.serverVersion = pkt.version;
      if (pkt.password && !this.password) {
        this.disconnect(false);
        this.onStatus("error", "This room requires a password.");
        return;
      }
      this.send({
        cmd: "Connect",
        game: this.game,
        name: this.slot,
        password: this.password || null,
        uuid: makeUuid(),
        version: newestVersion({ major: 0, minor: 5, build: 0, class: "Version" }, this.serverVersion),
        items_handling: this.itemsHandling,
        tags: ["Tracker"],
        slot_data: true,
      });
    }

    onRefused(pkt) {
      const errs = Array.isArray(pkt.errors) ? pkt.errors : [];
      if (errs.includes("InvalidItemsHandling") && this.itemsHandling !== 0) {
        this.itemsHandling = 0;
        this.send({
          cmd: "Connect",
          game: this.game,
          name: this.slot,
          password: this.password || null,
          uuid: makeUuid(),
          version: newestVersion({ major: 0, minor: 5, build: 0, class: "Version" }, this.serverVersion),
          items_handling: 0,
          tags: ["Tracker"],
          slot_data: true,
        });
        return;
      }
      const msg = errs.map((e) => REFUSALS[e] || e).join(" ") || "Connection refused.";
      this.disconnect(false);
      this.onStatus("error", msg);
    }

    onConnected(pkt) {
      const ownInfo = pkt.slot_info?.[pkt.slot];
      if (ownInfo?.game && ownInfo.game !== this.game) {
        this.disconnect(false);
        this.onStatus("error", `Slot "${this.slot}" plays ${ownInfo.game}, not ${this.game}.`);
        return;
      }
      this.ownSlot = pkt.slot;
      this.team = pkt.team ?? 0;
      this.liveUrl = this.socket.url;
      this.everConnected = true;
      this.attempt = 0;
      this.slotData = pkt.slot_data && typeof pkt.slot_data === "object" ? pkt.slot_data : {};

      this.players = new Map(
        (pkt.players || [])
          .filter((p) => p.team === this.team)
          .map((p) => [p.slot, p.alias || p.name])
      );
      const games = new Set();
      this.slotGames = new Map();
      for (const [s, info] of Object.entries(pkt.slot_info || {})) {
        if (info?.game) {
          this.slotGames.set(Number(s), info.game);
          games.add(info.game);
        }
      }

      const checked = Array.isArray(pkt.checked_locations) ? pkt.checked_locations : [];
      const missing = Array.isArray(pkt.missing_locations) ? pkt.missing_locations : [];
      this.checkedIds = new Set(checked);
      this.activeLocationIds = new Set([...checked, ...missing]);
      this.receivedCounts = { disc: 0, agility: 0, obedience: 0, flying_disc: 0, trick_book: 0 };
      this.lastReceivedIndex = 0;

      const pname = this.players.get(this.ownSlot) || this.slot;
      this.onStatus("connected", `Live · ${pname} (${this.checkedIds.size}/${this.activeLocationIds.size} checks)`);

      if (games.size > 0) {
        this.send({ cmd: "GetDataPackage", games: [...games] });
      }
      if (checked.length > 0) {
        this.send({ cmd: "LocationScouts", locations: checked, create_as_hint: 0 });
      }
      const hintKey = `_read_hints_${this.team}_${this.ownSlot}`;
      this.send({ cmd: "Get", keys: [hintKey] });
      this.send({ cmd: "SetNotify", keys: [hintKey] });
      this.onChange();
    }

    onDataPackage(pkt) {
      const games = pkt?.data?.games || {};
      for (const [gname, gdata] of Object.entries(games)) {
        if (gdata?.item_name_to_id) {
          const m = new Map();
          for (const [name, id] of Object.entries(gdata.item_name_to_id)) m.set(Number(id), name);
          this.gameItemNames.set(gname, m);
        }
        if (gdata?.location_name_to_id) {
          const m = new Map();
          for (const [name, id] of Object.entries(gdata.location_name_to_id)) m.set(Number(id), name);
          this.gameLocNames.set(gname, m);
        }
      }
      // Refresh already-scouted names if DataPackage arrived after LocationInfo
      if (this.rawScouted) {
        for (const loc of this.rawScouted.values()) this.storeScout(loc);
      }
      if (this.rawHints) this.parseHints(this.rawHints);
      this.onChange();
    }

    resolveItemName(itemId, forSlot) {
      const game = this.slotGames.get(forSlot);
      const map = game ? this.gameItemNames.get(game) : null;
      return (map && map.get(Number(itemId))) || `Item #${itemId}`;
    }

    resolveLocationName(locId, forSlot) {
      const game = this.slotGames.get(forSlot);
      const map = game ? this.gameLocNames.get(game) : null;
      return (map && map.get(Number(locId))) || `Location #${locId}`;
    }

    storeScout(loc) {
      const locId = Number(loc.location);
      const recv = Number(loc.player);
      const itemName = this.resolveItemName(loc.item, recv);
      const playerName = this.players.get(recv) || `Player ${recv}`;
      this.scouted.set(locId, {
        itemName,
        playerName,
        isForeign: recv !== this.ownSlot,
        flags: Number(loc.flags || 0),
      });
    }

    onLocationInfo(pkt) {
      if (!this.rawScouted) this.rawScouted = new Map();
      for (const loc of pkt.locations || []) {
        this.rawScouted.set(Number(loc.location), loc);
        this.storeScout(loc);
      }
      this.onChange();
    }

    onReceivedItems(pkt) {
      const start = Number(pkt.index || 0);
      const items = Array.isArray(pkt.items) ? pkt.items : [];
      if (start === 0) {
        this.receivedCounts = { disc: 0, agility: 0, obedience: 0, flying_disc: 0, trick_book: 0 };
        this.lastReceivedIndex = 0;
      }
      let cur = start;
      for (const it of items) {
        if (cur >= this.lastReceivedIndex) {
          const id = Number(it.item);
          if (id === 5400001) this.receivedCounts.disc = Math.min(4, this.receivedCounts.disc + 1);
          else if (id === 5400002) this.receivedCounts.agility = Math.min(4, this.receivedCounts.agility + 1);
          else if (id === 5400003) this.receivedCounts.obedience = Math.min(4, this.receivedCounts.obedience + 1);
          else if (id === 5400004) this.receivedCounts.flying_disc = 1;
          else if (id === 5400005) this.receivedCounts.trick_book = Math.min(2, this.receivedCounts.trick_book + 1);
          this.lastReceivedIndex = cur + 1;
        }
        cur++;
      }
      this.onChange();
    }

    onRoomUpdate(pkt) {
      if (Array.isArray(pkt.players)) {
        for (const p of pkt.players) {
          if (p.team === this.team) this.players.set(p.slot, p.alias || p.name);
        }
      }
      if (Array.isArray(pkt.checked_locations) && pkt.checked_locations.length > 0) {
        const newlyChecked = [];
        for (const id of pkt.checked_locations) {
          if (!this.checkedIds.has(id)) {
            this.checkedIds.add(id);
            newlyChecked.push(id);
          }
        }
        if (newlyChecked.length > 0) {
          this.send({ cmd: "LocationScouts", locations: newlyChecked, create_as_hint: 0 });
        }
        const pname = this.players.get(this.ownSlot) || this.slot;
        this.onStatus("connected", `Live · ${pname} (${this.checkedIds.size}/${this.activeLocationIds.size} checks)`);
        this.onChange();
      }
    }

    parseHints(arr) {
      if (!Array.isArray(arr)) return;
      this.rawHints = arr;
      this.hints = arr.map((h) => {
        const finder = Number(h.finding_player);
        const receiver = Number(h.receiving_player);
        return {
          locId: Number(h.location),
          locName: this.resolveLocationName(h.location, finder),
          itemName: this.resolveItemName(h.item, receiver),
          finderSlot: finder,
          receiverSlot: receiver,
          finderName: this.players.get(finder) || `Player ${finder}`,
          receiverName: this.players.get(receiver) || `Player ${receiver}`,
          found: Boolean(h.found),
          flags: Number(h.item_flags || 0),
        };
      });
    }

    onRetrieved(pkt) {
      const hintKey = `_read_hints_${this.team}_${this.ownSlot}`;
      if (pkt.keys && Array.isArray(pkt.keys[hintKey])) {
        this.parseHints(pkt.keys[hintKey]);
        this.onChange();
      }
    }

    onSetReply(pkt) {
      const hintKey = `_read_hints_${this.team}_${this.ownSlot}`;
      if (pkt.key === hintKey && Array.isArray(pkt.value)) {
        this.parseHints(pkt.value);
        this.onChange();
      }
    }
  }

  /**
   * Parse an Archipelago Spoiler.txt log (single-player or multiworld).
   * Returns { players: string[], byPlayer: Map<playerName, Map<locName, { itemName, receiverName }>> }.
   */
  function parseSpoilerLog(text) {
    const lines = String(text || "").split(/\r?\n/);
    const locStart = lines.findIndex((l) => /^Locations:\s*$/.test(l.trim()));
    if (locStart < 0) {
      throw new Error("Could not find a 'Locations:' section in this Spoiler.txt file.");
    }
    const byPlayer = new Map();
    for (let i = locStart + 1; i < lines.length; ++i) {
      const line = lines[i].trim();
      if (!line) continue;
      if (/^(Playthrough|Paths|Shops|Entrances):/.test(line)) break;
      const sep = line.indexOf(": ");
      if (sep < 0) continue;
      let locPart = line.slice(0, sep).trim();
      let itemPart = line.slice(sep + 2).trim();

      // Multiworld format: "Location Name (Player1): Item Name (Player2)"
      let owner = "Solo";
      const locPlayerMatch = locPart.match(/^(.*)\s+\(([^()]+)\)$/);
      if (locPlayerMatch) {
        locPart = locPlayerMatch[1].trim();
        owner = locPlayerMatch[2].trim();
      }
      let receiver = owner;
      const itemPlayerMatch = itemPart.match(/^(.*)\s+\(([^()]+)\)$/);
      if (itemPlayerMatch) {
        itemPart = itemPlayerMatch[1].trim();
        receiver = itemPlayerMatch[2].trim();
      }
      if (!byPlayer.has(owner)) byPlayer.set(owner, new Map());
      byPlayer.get(owner).set(locPart, { itemName: itemPart, receiverName: receiver });
    }
    const players = Array.from(byPlayer.keys());
    if (players.length === 0) {
      throw new Error("No location placements found in Spoiler.txt.");
    }
    return { players, byPlayer };
  }

  window.NintendogsTracker = {
    NintendogsRoomTracker,
    parseSpoilerLog,
  };
})();
