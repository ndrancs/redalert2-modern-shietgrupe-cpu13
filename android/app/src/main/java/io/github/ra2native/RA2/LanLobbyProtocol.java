// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.ra2native.RA2;

import java.util.ArrayList;
import java.util.List;

/**
 * Pure-Java wire codec for the Mod Shell CnCNet-style LAN Lobby & Waiting Room.
 * Zero Android imports so it is directly host-testable in CI.
 *
 * Transport:
 * - UDP port 26399: BEACON (hosted rooms), PRESENCE (players online), LCHAT (lobby chat)
 * - TCP port 26398: HELLO, WELCOME, STATE, SLOT, READY, CHAT, KICK, LAUNCH, BYE
 */
final class LanLobbyProtocol {

    static final int UDP_DISCOVERY_PORT = 26399;
    static final int TCP_ROOM_PORT = 26398;

    static final int SLOT_CLOSED = 0;
    static final int SLOT_HOST = 1;
    static final int SLOT_HUMAN = 2;
    static final int SLOT_AI = 3;

    static final class DiscoveredRoom {
        final String roomId;
        final String roomName;
        final String hostName;
        final String hostIp;
        final int hostPort;
        final String modName;
        final String mapName;
        final int players;
        final int maxPlayers;
        final int gameSpeed;
        long lastSeenMs;

        DiscoveredRoom(String roomId, String roomName, String hostName, String hostIp,
                       int hostPort, String modName, String mapName,
                       int players, int maxPlayers, int gameSpeed, long lastSeenMs) {
            this.roomId = safe(roomId);
            this.roomName = safe(roomName);
            this.hostName = safe(hostName);
            this.hostIp = safe(hostIp);
            this.hostPort = hostPort;
            this.modName = safe(modName);
            this.mapName = safe(mapName);
            this.players = players;
            this.maxPlayers = maxPlayers;
            this.gameSpeed = clamp(gameSpeed, 0, 6);
            this.lastSeenMs = lastSeenMs;
        }
    }

    static final class LanPeerPresence {
        final String peerId;
        final String name;
        final String ip;
        final String modName;
        long lastSeenMs;

        LanPeerPresence(String peerId, String name, String ip, String modName, long lastSeenMs) {
            this.peerId = safe(peerId);
            this.name = safe(name);
            this.ip = safe(ip);
            this.modName = safe(modName);
            this.lastSeenMs = lastSeenMs;
        }
    }

    static final class RoomSlot {
        int index;
        int type;      // SLOT_CLOSED / HOST / HUMAN / AI
        String name = "";
        String ip = "";
        int aiDiff = 2;   // 1=Easy, 2=Medium, 3=Brutal (matches ModShellActivity spinner pos)
        int sidePos = 0;  // 0=Random
        int colorPos = 0; // 0=Rnd
        int startPos = 0; // 0=random, 1..8
        int teamPos = 0;  // 0='-', 1..4=A..D
        boolean ready;
        String contentHash = "";

        RoomSlot(int index, int type) {
            this.index = index;
            this.type = type;
        }

        RoomSlot copy() {
            RoomSlot s = new RoomSlot(index, type);
            s.name = name;
            s.ip = ip;
            s.aiDiff = aiDiff;
            s.sidePos = sidePos;
            s.colorPos = colorPos;
            s.startPos = startPos;
            s.teamPos = teamPos;
            s.ready = ready;
            s.contentHash = contentHash;
            return s;
        }
    }

    static final class RoomSettings {
        String roomName = "LAN Game";
        String modName = "";
        String mode = "Standard";
        String mapKey = "";
        String mapName = "";
        int maxPlayers = 8;
        int gameSpeed = 1; // 0=Fastest .. 6=Slowest
        int creditsIdx = 3;
        int unitsIdx = 0;
        boolean shortGame = true;
        boolean superweapons = true;
        boolean mcvRepacks = true;
        boolean crates = false;
        boolean buildOffAlly = true;
        boolean bases = true;
        String contentHash = "";
        String modOptionsEnv = "";

        RoomSettings copy() {
            RoomSettings r = new RoomSettings();
            r.roomName = roomName;
            r.modName = modName;
            r.mode = mode;
            r.mapKey = mapKey;
            r.mapName = mapName;
            r.maxPlayers = maxPlayers;
            r.gameSpeed = gameSpeed;
            r.creditsIdx = creditsIdx;
            r.unitsIdx = unitsIdx;
            r.shortGame = shortGame;
            r.superweapons = superweapons;
            r.mcvRepacks = mcvRepacks;
            r.crates = crates;
            r.buildOffAlly = buildOffAlly;
            r.bases = bases;
            r.contentHash = contentHash;
            r.modOptionsEnv = modOptionsEnv;
            return r;
        }
    }

    static final class LaunchPayload {
        final int gameSpeed;
        final String peerIpsCsv;
        final String optionsCsv;
        final String modOptionsEnv;

        LaunchPayload(int gameSpeed, String peerIpsCsv, String optionsCsv) {
            this(gameSpeed, peerIpsCsv, optionsCsv, "");
        }

        LaunchPayload(int gameSpeed, String peerIpsCsv, String optionsCsv, String modOptionsEnv) {
            this.gameSpeed = clamp(gameSpeed, 0, 6);
            this.peerIpsCsv = safe(peerIpsCsv);
            this.optionsCsv = safe(optionsCsv);
            this.modOptionsEnv = safe(modOptionsEnv);
        }
    }

    private LanLobbyProtocol() {
    }

    static String escape(String s) {
        if (s == null) return "";
        StringBuilder sb = new StringBuilder(s.length() + 4);
        for (int i = 0; i < s.length(); ++i) {
            char c = s.charAt(i);
            if (c == '\\') sb.append("\\\\");
            else if (c == '|') sb.append("\\p");
            else if (c == '\n') sb.append("\\n");
            else if (c == '\r') sb.append("");
            else if (c == ';') sb.append("\\s");
            else sb.append(c);
        }
        return sb.toString();
    }

    static String unescape(String s) {
        if (s == null) return "";
        StringBuilder sb = new StringBuilder(s.length());
        for (int i = 0; i < s.length(); ++i) {
            char c = s.charAt(i);
            if (c == '\\' && i + 1 < s.length()) {
                char n = s.charAt(++i);
                if (n == 'p') sb.append('|');
                else if (n == 'n') sb.append('\n');
                else if (n == 's') sb.append(';');
                else sb.append(n);
            } else {
                sb.append(c);
            }
        }
        return sb.toString();
    }

    static String[] splitFields(String line) {
        if (line == null || line.isEmpty()) return new String[0];
        String[] raw = line.split("\\|", -1);
        String[] out = new String[raw.length];
        for (int i = 0; i < raw.length; ++i) out[i] = unescape(raw[i]);
        return out;
    }

    static String encodeBeacon(DiscoveredRoom r) {
        return "BEACON|" + escape(r.roomId) + "|" + escape(r.roomName) + "|" + escape(r.hostName)
                + "|" + escape(r.hostIp) + "|" + r.hostPort + "|" + escape(r.modName)
                + "|" + escape(r.mapName) + "|" + r.players + "|" + r.maxPlayers + "|" + r.gameSpeed;
    }

    static DiscoveredRoom decodeBeacon(String line, String fallbackIp, long nowMs) {
        String[] f = splitFields(line);
        if (f.length < 11 || !"BEACON".equals(f[0])) return null;
        String ip = f[4].isEmpty() ? safe(fallbackIp) : f[4];
        return new DiscoveredRoom(
                f[1], f[2], f[3], ip,
                parseInt(f[5], TCP_ROOM_PORT),
                f[6], f[7],
                parseInt(f[8], 1),
                clamp(parseInt(f[9], 8), 2, 8),
                clamp(parseInt(f[10], 1), 0, 6),
                nowMs);
    }

    static String encodePresence(LanPeerPresence p) {
        return "PRESENCE|" + escape(p.peerId) + "|" + escape(p.name) + "|" + escape(p.ip) + "|" + escape(p.modName);
    }

    static LanPeerPresence decodePresence(String line, String fallbackIp, long nowMs) {
        String[] f = splitFields(line);
        if (f.length < 5 || !"PRESENCE".equals(f[0])) return null;
        String ip = f[3].isEmpty() ? safe(fallbackIp) : f[3];
        return new LanPeerPresence(f[1], f[2], ip, f[4], nowMs);
    }

    static String encodeLobbyChat(String sender, String text) {
        return "LCHAT|" + escape(sender) + "|" + escape(text);
    }

    static String encodeHello(String name, String modName) {
        return encodeHello(name, modName, "");
    }

    static String encodeHello(String name, String modName, String contentHash) {
        return "HELLO|" + escape(name) + "|" + escape(modName) + "|" + escape(contentHash);
    }

    static String encodeHash(int slotIndex, String contentHash) {
        return "HASH|" + slotIndex + "|" + escape(contentHash);
    }

    static String encodeWelcome(int slotIndex) {
        return "WELCOME|" + slotIndex;
    }

    static String encodeSlotUpdate(int slotIndex, int sidePos, int colorPos, int startPos, int teamPos) {
        return "SLOT|" + slotIndex + "|" + sidePos + "|" + colorPos + "|" + startPos + "|" + teamPos;
    }

    static String encodeReady(int slotIndex, boolean ready) {
        return "READY|" + slotIndex + "|" + (ready ? "1" : "0");
    }

    static String encodeChat(String sender, String text) {
        return "CHAT|" + escape(sender) + "|" + escape(text);
    }

    static String encodeKick(String reason) {
        return "KICK|" + escape(reason);
    }

    static String encodeLaunch(LaunchPayload p) {
        return "LAUNCH|" + p.gameSpeed + "|" + escape(p.peerIpsCsv) + "|" + escape(p.optionsCsv)
                + "|" + escape(p.modOptionsEnv);
    }

    static LaunchPayload decodeLaunch(String line) {
        String[] f = splitFields(line);
        if (f.length < 4 || !"LAUNCH".equals(f[0])) return null;
        String modOpts = f.length >= 5 ? f[4] : "";
        return new LaunchPayload(parseInt(f[1], 1), f[2], f[3], modOpts);
    }

    static String encodeState(RoomSettings rs, RoomSlot[] slots) {
        StringBuilder sb = new StringBuilder(512);
        sb.append("STATE|")
                .append(escape(rs.roomName)).append('|')
                .append(escape(rs.modName)).append('|')
                .append(escape(rs.mode)).append('|')
                .append(escape(rs.mapKey)).append('|')
                .append(escape(rs.mapName)).append('|')
                .append(rs.maxPlayers).append('|')
                .append(rs.gameSpeed).append('|')
                .append(rs.creditsIdx).append('|')
                .append(rs.unitsIdx).append('|')
                .append(rs.shortGame ? 1 : 0).append('|')
                .append(rs.superweapons ? 1 : 0).append('|')
                .append(rs.mcvRepacks ? 1 : 0).append('|')
                .append(rs.crates ? 1 : 0).append('|')
                .append(rs.buildOffAlly ? 1 : 0).append('|')
                .append(rs.bases ? 1 : 0);
        for (int i = 0; i < 8; ++i) {
            RoomSlot s = (slots != null && i < slots.length && slots[i] != null)
                    ? slots[i] : new RoomSlot(i, SLOT_CLOSED);
            sb.append('|')
                    .append(s.type).append(',')
                    .append(escapeSlotField(s.name)).append(',')
                    .append(escapeSlotField(s.ip)).append(',')
                    .append(s.aiDiff).append(',')
                    .append(s.sidePos).append(',')
                    .append(s.colorPos).append(',')
                    .append(s.startPos).append(',')
                    .append(s.teamPos).append(',')
                    .append(s.ready ? 1 : 0).append(',')
                    .append(escapeSlotField(s.contentHash));
        }
        sb.append('|').append(escape(rs.contentHash))
                .append('|').append(escape(rs.modOptionsEnv));
        return sb.toString();
    }

    static boolean decodeState(String line, RoomSettings rsOut, RoomSlot[] slotsOut) {
        String[] f = splitFields(line);
        if (f.length < 24 || !"STATE".equals(f[0])) return false;
        rsOut.roomName = f[1];
        rsOut.modName = f[2];
        rsOut.mode = f[3];
        rsOut.mapKey = f[4];
        rsOut.mapName = f[5];
        rsOut.maxPlayers = clamp(parseInt(f[6], 8), 2, 8);
        rsOut.gameSpeed = clamp(parseInt(f[7], 1), 0, 6);
        rsOut.creditsIdx = Math.max(0, parseInt(f[8], 3));
        rsOut.unitsIdx = clamp(parseInt(f[9], 0), 0, 10);
        rsOut.shortGame = "1".equals(f[10]);
        rsOut.superweapons = "1".equals(f[11]);
        rsOut.mcvRepacks = "1".equals(f[12]);
        rsOut.crates = "1".equals(f[13]);
        rsOut.buildOffAlly = "1".equals(f[14]);
        rsOut.bases = "1".equals(f[15]);
        for (int i = 0; i < 8; ++i) {
            String[] sf = f[16 + i].split(",", -1);
            RoomSlot s = new RoomSlot(i, sf.length > 0 ? parseInt(sf[0], SLOT_CLOSED) : SLOT_CLOSED);
            if (sf.length > 1) s.name = unescapeSlotField(sf[1]);
            if (sf.length > 2) s.ip = unescapeSlotField(sf[2]);
            if (sf.length > 3) s.aiDiff = clamp(parseInt(sf[3], 2), 0, 3);
            if (sf.length > 4) s.sidePos = Math.max(0, parseInt(sf[4], 0));
            if (sf.length > 5) s.colorPos = Math.max(0, parseInt(sf[5], 0));
            if (sf.length > 6) s.startPos = clamp(parseInt(sf[6], 0), 0, 8);
            if (sf.length > 7) s.teamPos = clamp(parseInt(sf[7], 0), 0, 4);
            if (sf.length > 8) s.ready = "1".equals(sf[8]);
            if (sf.length > 9) s.contentHash = unescapeSlotField(sf[9]);
            slotsOut[i] = s;
        }
        rsOut.contentHash = f.length >= 25 ? f[24] : "";
        rsOut.modOptionsEnv = f.length >= 26 ? f[25] : "";
        return true;
    }

    static String formatLanOptionsCsv(int credits, int units, boolean shortGame, boolean superweapons,
                                      boolean mcvRepacks, boolean crates, boolean buildOffAlly, boolean bases) {
        return "credits=" + credits
                + ",units=" + units
                + ",short=" + (shortGame ? 1 : 0)
                + ",sw=" + (superweapons ? 1 : 0)
                + ",mcv=" + (mcvRepacks ? 1 : 0)
                + ",crates=" + (crates ? 1 : 0)
                + ",ally=" + (buildOffAlly ? 1 : 0)
                + ",bases=" + (bases ? 1 : 0);
    }

    static String joinPeerIps(List<String> ips) {
        if (ips == null || ips.isEmpty()) return "";
        List<String> unique = new ArrayList<>();
        for (String ip : ips) {
            if (ip != null && !ip.trim().isEmpty() && !unique.contains(ip.trim())) {
                unique.add(ip.trim());
            }
        }
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < unique.size(); ++i) {
            if (i > 0) sb.append(',');
            sb.append(unique.get(i));
        }
        return sb.toString();
    }

    private static String escapeSlotField(String s) {
        if (s == null) return "";
        return s.replace("^", "^c").replace(",", "^m").replace("|", "^p");
    }

    private static String unescapeSlotField(String s) {
        if (s == null) return "";
        return s.replace("^p", "|").replace("^m", ",").replace("^c", "^");
    }

    private static String safe(String s) {
        return s == null ? "" : s;
    }

    private static int parseInt(String s, int def) {
        try {
            return Integer.parseInt(s.trim());
        } catch (Exception e) {
            return def;
        }
    }

    private static int clamp(int v, int lo, int hi) {
        return Math.max(lo, Math.min(hi, v));
    }
}
