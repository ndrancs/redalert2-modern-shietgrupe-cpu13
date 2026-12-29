// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.ra2native.RA2;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Handler;
import android.os.Looper;

import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Enumeration;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.UUID;

/**
 * Pure-Android LAN Discovery, Presence, Lobby Chat, and TCP Waiting Room manager.
 * Works over local Wi-Fi, Android Hotspot, ZeroTier, and Tailscale.
 */
final class LanLobbyManager {

    interface Listener {
        void onLobbyUpdated(List<LanLobbyProtocol.DiscoveredRoom> rooms,
                            List<LanLobbyProtocol.LanPeerPresence> peers);
        void onLobbyChat(String sender, String text);
        void onRoomState(LanLobbyProtocol.RoomSettings settings,
                         LanLobbyProtocol.RoomSlot[] slots,
                         int mySlotIndex,
                         boolean isHost);
        void onRoomChat(String sender, String text);
        void onRoomError(String message);
        void onRoomKicked(String reason);
        void onRoomLaunch(LanLobbyProtocol.LaunchPayload payload);
    }

    private final Context appContext;
    private final Listener listener;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final String peerId = UUID.randomUUID().toString().substring(0, 8);
    private final String roomId = UUID.randomUUID().toString().substring(0, 8);

    private WifiManager.MulticastLock multicastLock;
    private volatile boolean discoveryRunning;
    private DatagramSocket udpSocket;
    private Thread udpRecvThread;
    private Thread udpBeaconThread;

    private volatile String localName = "Commander";
    private volatile String modName = "";
    private volatile String localIp = "127.0.0.1";

    private final Map<String, LanLobbyProtocol.DiscoveredRoom> rooms = new LinkedHashMap<>();
    private final Map<String, LanLobbyProtocol.LanPeerPresence> peers = new LinkedHashMap<>();

    // Room state (host or guest)
    private volatile boolean isHost;
    private volatile boolean inRoom;
    private volatile int mySlotIndex = -1;
    private LanLobbyProtocol.RoomSettings roomSettings = new LanLobbyProtocol.RoomSettings();
    private final LanLobbyProtocol.RoomSlot[] roomSlots = new LanLobbyProtocol.RoomSlot[8];

    // Host TCP server
    private ServerSocket serverSocket;
    private Thread acceptThread;
    private final List<GuestConn> guests = Collections.synchronizedList(new ArrayList<>());

    // Guest TCP client
    private Socket guestSocket;
    private BufferedWriter guestWriter;
    private Thread guestRecvThread;

    private final class GuestConn {
        final Socket socket;
        final BufferedWriter writer;
        final String ip;
        int slotIndex;
        String name;

        GuestConn(Socket socket, BufferedWriter writer, String ip, int slotIndex, String name) {
            this.socket = socket;
            this.writer = writer;
            this.ip = ip;
            this.slotIndex = slotIndex;
            this.name = name;
        }

        synchronized void send(String line) {
            try {
                writer.write(line);
                writer.write('\n');
                writer.flush();
            } catch (Throwable ignored) {
            }
        }

        void closeQuietly() {
            try {
                socket.close();
            } catch (Throwable ignored) {
            }
        }
    }

    LanLobbyManager(Context context, Listener listener) {
        this.appContext = context.getApplicationContext();
        this.listener = listener;
        for (int i = 0; i < 8; ++i) roomSlots[i] = new LanLobbyProtocol.RoomSlot(i, LanLobbyProtocol.SLOT_CLOSED);
        refreshLocalIp();
    }

    String getLocalIp() {
        return localIp;
    }

    void refreshLocalIp() {
        String best = "127.0.0.1";
        try {
            Enumeration<NetworkInterface> ifaces = NetworkInterface.getNetworkInterfaces();
            while (ifaces != null && ifaces.hasMoreElements()) {
                NetworkInterface ni = ifaces.nextElement();
                if (!ni.isUp() || ni.isLoopback()) continue;
                Enumeration<InetAddress> addrs = ni.getInetAddresses();
                while (addrs.hasMoreElements()) {
                    InetAddress a = addrs.nextElement();
                    if (a instanceof Inet4Address && !a.isLoopbackAddress() && !a.isLinkLocalAddress()) {
                        best = a.getHostAddress();
                        if (ni.getName().startsWith("wlan") || ni.getName().startsWith("ap")) {
                            localIp = best;
                            return;
                        }
                    }
                }
            }
        } catch (Throwable ignored) {
        }
        localIp = best;
    }

    private List<InetAddress> getBroadcastTargets() {
        List<InetAddress> targets = new ArrayList<>();
        try {
            targets.add(InetAddress.getByName("255.255.255.255"));
            Enumeration<NetworkInterface> ifaces = NetworkInterface.getNetworkInterfaces();
            while (ifaces != null && ifaces.hasMoreElements()) {
                NetworkInterface ni = ifaces.nextElement();
                if (!ni.isUp() || ni.isLoopback()) continue;
                for (InterfaceAddress ia : ni.getInterfaceAddresses()) {
                    InetAddress b = ia.getBroadcast();
                    if (b instanceof Inet4Address && !targets.contains(b)) {
                        targets.add(b);
                    }
                }
            }
        } catch (Throwable ignored) {
        }
        return targets;
    }

    void startDiscovery(String playerName, String modTitle) {
        this.localName = (playerName != null && !playerName.trim().isEmpty()) ? playerName.trim() : "Commander";
        this.modName = modTitle != null ? modTitle : "";
        refreshLocalIp();
        if (discoveryRunning) {
            broadcastNow();
            return;
        }
        discoveryRunning = true;
        acquireMulticastLock();
        try {
            udpSocket = new DatagramSocket(null);
            udpSocket.setReuseAddress(true);
            udpSocket.setBroadcast(true);
            udpSocket.bind(new InetSocketAddress(LanLobbyProtocol.UDP_DISCOVERY_PORT));
        } catch (Throwable t) {
            try {
                udpSocket = new DatagramSocket();
                udpSocket.setBroadcast(true);
            } catch (Throwable ignored) {
                udpSocket = null;
            }
        }
        udpRecvThread = new Thread(this::udpRecvLoop, "LanLobbyUdpRecv");
        udpRecvThread.setDaemon(true);
        udpRecvThread.start();

        udpBeaconThread = new Thread(this::udpBeaconLoop, "LanLobbyUdpBeacon");
        udpBeaconThread.setDaemon(true);
        udpBeaconThread.start();
    }

    void updateIdentity(String playerName, String modTitle) {
        if (playerName != null && !playerName.trim().isEmpty()) this.localName = playerName.trim();
        if (modTitle != null) this.modName = modTitle;
        broadcastNow();
    }

    void sendLobbyChat(String text) {
        if (text == null || text.trim().isEmpty()) return;
        final String msg = LanLobbyProtocol.encodeLobbyChat(localName, text.trim());
        sendUdpBroadcast(msg);
        main.post(() -> listener.onLobbyChat(localName, text.trim()));
    }

    void broadcastNow() {
        if (!discoveryRunning) return;
        new Thread(() -> {
            LanLobbyProtocol.LanPeerPresence self = new LanLobbyProtocol.LanPeerPresence(
                    peerId, localName, localIp, modName, System.currentTimeMillis());
            sendUdpBroadcast(LanLobbyProtocol.encodePresence(self));
            if (isHost && inRoom && serverSocket != null && !serverSocket.isClosed()) {
                int players = countActiveHumans();
                LanLobbyProtocol.DiscoveredRoom r = new LanLobbyProtocol.DiscoveredRoom(
                        roomId, roomSettings.roomName, localName, localIp,
                        serverSocket.getLocalPort(), modName, roomSettings.mapName,
                        players, roomSettings.maxPlayers, roomSettings.gameSpeed,
                        System.currentTimeMillis());
                sendUdpBroadcast(LanLobbyProtocol.encodeBeacon(r));
            }
        }, "LanBeaconOnce").start();
    }

    private void udpBeaconLoop() {
        while (discoveryRunning) {
            long now = System.currentTimeMillis();
            LanLobbyProtocol.LanPeerPresence self = new LanLobbyProtocol.LanPeerPresence(
                    peerId, localName, localIp, modName, now);
            sendUdpBroadcast(LanLobbyProtocol.encodePresence(self));
            if (isHost && inRoom && serverSocket != null && !serverSocket.isClosed()) {
                LanLobbyProtocol.DiscoveredRoom r = new LanLobbyProtocol.DiscoveredRoom(
                        roomId, roomSettings.roomName, localName, localIp,
                        serverSocket.getLocalPort(), modName, roomSettings.mapName,
                        countActiveHumans(), roomSettings.maxPlayers, roomSettings.gameSpeed, now);
                sendUdpBroadcast(LanLobbyProtocol.encodeBeacon(r));
            }
            pruneAndNotify(now);
            try {
                Thread.sleep(1200);
            } catch (InterruptedException e) {
                break;
            }
        }
    }

    private void sendUdpBroadcast(String line) {
        DatagramSocket ds = udpSocket;
        if (ds == null || ds.isClosed()) return;
        byte[] data = line.getBytes(StandardCharsets.UTF_8);
        for (InetAddress target : getBroadcastTargets()) {
            try {
                ds.send(new DatagramPacket(data, data.length, target, LanLobbyProtocol.UDP_DISCOVERY_PORT));
            } catch (Throwable ignored) {
            }
        }
    }

    private void udpRecvLoop() {
        byte[] buf = new byte[4096];
        while (discoveryRunning && udpSocket != null && !udpSocket.isClosed()) {
            try {
                DatagramPacket pkt = new DatagramPacket(buf, buf.length);
                udpSocket.receive(pkt);
                String line = new String(pkt.getData(), pkt.getOffset(), pkt.getLength(), StandardCharsets.UTF_8).trim();
                String senderIp = pkt.getAddress() != null ? pkt.getAddress().getHostAddress() : "";
                long now = System.currentTimeMillis();
                if (line.startsWith("BEACON|")) {
                    LanLobbyProtocol.DiscoveredRoom r = LanLobbyProtocol.decodeBeacon(line, senderIp, now);
                    if (r != null && !r.roomId.equals(roomId)) {
                        synchronized (rooms) {
                            rooms.put(r.roomId, r);
                        }
                        pruneAndNotify(now);
                    }
                } else if (line.startsWith("PRESENCE|")) {
                    LanLobbyProtocol.LanPeerPresence p = LanLobbyProtocol.decodePresence(line, senderIp, now);
                    if (p != null) {
                        synchronized (peers) {
                            peers.put(p.peerId, p);
                        }
                        pruneAndNotify(now);
                    }
                } else if (line.startsWith("LCHAT|")) {
                    String[] f = LanLobbyProtocol.splitFields(line);
                    if (f.length >= 3 && !f[1].equals(localName)) {
                        final String sender = f[1], text = f[2];
                        main.post(() -> listener.onLobbyChat(sender, text));
                    }
                }
            } catch (Throwable ignored) {
                if (!discoveryRunning) break;
            }
        }
    }

    private void pruneAndNotify(long now) {
        final List<LanLobbyProtocol.DiscoveredRoom> rList;
        final List<LanLobbyProtocol.LanPeerPresence> pList;
        synchronized (rooms) {
            rooms.entrySet().removeIf(e -> now - e.getValue().lastSeenMs > 6500);
            rList = new ArrayList<>(rooms.values());
        }
        synchronized (peers) {
            peers.entrySet().removeIf(e -> now - e.getValue().lastSeenMs > 6500);
            pList = new ArrayList<>(peers.values());
        }
        main.post(() -> listener.onLobbyUpdated(rList, pList));
    }

    // ------------------------------------------------------------------
    // Host Room
    // ------------------------------------------------------------------

    synchronized void hostRoom(LanLobbyProtocol.RoomSettings initial, String hostName) {
        leaveRoom();
        this.localName = (hostName != null && !hostName.trim().isEmpty()) ? hostName.trim() : "Commander";
        this.isHost = true;
        this.inRoom = true;
        this.mySlotIndex = 0;
        this.roomSettings = initial.copy();
        for (int i = 0; i < 8; ++i) {
            roomSlots[i] = new LanLobbyProtocol.RoomSlot(i, LanLobbyProtocol.SLOT_CLOSED);
        }
        roomSlots[0].type = LanLobbyProtocol.SLOT_HOST;
        roomSlots[0].name = localName;
        roomSlots[0].ip = localIp;
        roomSlots[0].ready = true;
        if (roomSettings.maxPlayers >= 2) {
            roomSlots[1].type = LanLobbyProtocol.SLOT_AI;
            roomSlots[1].aiDiff = 2; // Medium AI default
            roomSlots[1].ready = true;
        }
        try {
            serverSocket = new ServerSocket();
            serverSocket.setReuseAddress(true);
            try {
                serverSocket.bind(new InetSocketAddress(LanLobbyProtocol.TCP_ROOM_PORT));
            } catch (Throwable busy) {
                serverSocket.bind(new InetSocketAddress(0));
            }
        } catch (Throwable t) {
            inRoom = false;
            isHost = false;
            main.post(() -> listener.onRoomError("Could not start LAN room server: " + t.getMessage()));
            return;
        }
        acceptThread = new Thread(this::acceptLoop, "LanRoomAccept");
        acceptThread.setDaemon(true);
        acceptThread.start();
        notifyRoomStateAndBroadcast();
        broadcastNow();
    }

    private void acceptLoop() {
        while (inRoom && isHost && serverSocket != null && !serverSocket.isClosed()) {
            try {
                Socket s = serverSocket.accept();
                s.setTcpNoDelay(true);
                new Thread(() -> handleGuest(s), "LanGuestHandler").start();
            } catch (Throwable ignored) {
                if (!inRoom) break;
            }
        }
    }

    private void handleGuest(Socket socket) {
        GuestConn conn = null;
        try {
            BufferedReader br = new BufferedReader(new InputStreamReader(socket.getInputStream(), StandardCharsets.UTF_8));
            BufferedWriter bw = new BufferedWriter(new OutputStreamWriter(socket.getOutputStream(), StandardCharsets.UTF_8));
            String ip = socket.getInetAddress() != null ? socket.getInetAddress().getHostAddress() : "";
            String hello = br.readLine();
            if (hello == null || !hello.startsWith("HELLO|")) {
                socket.close();
                return;
            }
            String[] hf = LanLobbyProtocol.splitFields(hello);
            String gname = (hf.length > 1 && !hf[1].trim().isEmpty()) ? hf[1].trim() : "Guest";
            String ghash = hf.length >= 4 ? hf[3].trim() : "";

            int slotIdx;
            synchronized (this) {
                slotIdx = findOpenSlotForGuest();
                if (slotIdx < 0) {
                    bw.write(LanLobbyProtocol.encodeKick("Room is full") + "\n");
                    bw.flush();
                    socket.close();
                    return;
                }
                roomSlots[slotIdx].type = LanLobbyProtocol.SLOT_HUMAN;
                roomSlots[slotIdx].name = gname;
                roomSlots[slotIdx].ip = ip;
                roomSlots[slotIdx].ready = false;
                roomSlots[slotIdx].contentHash = ghash;
                conn = new GuestConn(socket, bw, ip, slotIdx, gname);
                guests.add(conn);
                conn.send(LanLobbyProtocol.encodeWelcome(slotIdx));
                notifyRoomStateAndBroadcast();
            }
            final String joined = gname;
            broadcastRoomChat("SYSTEM", joined + " joined the room.");

            String line;
            while (inRoom && isHost && (line = br.readLine()) != null) {
                if (line.startsWith("SLOT|")) {
                    String[] f = LanLobbyProtocol.splitFields(line);
                    if (f.length >= 6) {
                        synchronized (this) {
                            int newStart = parseInt(f[4], 0);
                            if (newStart > 0) {
                                for (int k = 0; k < 8; ++k) {
                                    if (k != conn.slotIndex && roomSlots[k] != null && roomSlots[k].startPos == newStart) {
                                        roomSlots[k].startPos = 0;
                                    }
                                }
                            }
                            LanLobbyProtocol.RoomSlot sl = roomSlots[conn.slotIndex];
                            sl.sidePos = parseInt(f[2], 0);
                            sl.colorPos = parseInt(f[3], 0);
                            sl.startPos = newStart;
                            sl.teamPos = parseInt(f[5], 0);
                            notifyRoomStateAndBroadcast();
                        }
                    }
                } else if (line.startsWith("READY|")) {
                    String[] f = LanLobbyProtocol.splitFields(line);
                    if (f.length >= 3) {
                        synchronized (this) {
                            roomSlots[conn.slotIndex].ready = "1".equals(f[2]);
                            notifyRoomStateAndBroadcast();
                        }
                    }
                } else if (line.startsWith("HASH|")) {
                    String[] f = LanLobbyProtocol.splitFields(line);
                    if (f.length >= 3) {
                        synchronized (this) {
                            roomSlots[conn.slotIndex].contentHash = f[2].trim();
                            notifyRoomStateAndBroadcast();
                        }
                    }
                } else if (line.startsWith("CHAT|")) {
                    String[] f = LanLobbyProtocol.splitFields(line);
                    if (f.length >= 3) {
                        broadcastRoomChat(conn.name, f[2]);
                    }
                } else if (line.equals("BYE")) {
                    break;
                }
            }
        } catch (Throwable ignored) {
        } finally {
            if (conn != null) {
                guests.remove(conn);
                synchronized (this) {
                    if (isHost && inRoom && conn.slotIndex > 0 && conn.slotIndex < 8
                            && roomSlots[conn.slotIndex].type == LanLobbyProtocol.SLOT_HUMAN) {
                        roomSlots[conn.slotIndex] = new LanLobbyProtocol.RoomSlot(conn.slotIndex, LanLobbyProtocol.SLOT_CLOSED);
                        notifyRoomStateAndBroadcast();
                    }
                }
                broadcastRoomChat("SYSTEM", conn.name + " left the room.");
                conn.closeQuietly();
            }
        }
    }

    private int findOpenSlotForGuest() {
        int maxP = Math.min(8, Math.max(2, roomSettings.maxPlayers));
        for (int i = 1; i < maxP; ++i) {
            if (roomSlots[i].type == LanLobbyProtocol.SLOT_CLOSED) return i;
        }
        for (int i = 1; i < maxP; ++i) {
            if (roomSlots[i].type == LanLobbyProtocol.SLOT_AI) return i;
        }
        return -1;
    }

    // ------------------------------------------------------------------
    // Guest Join Room
    // ------------------------------------------------------------------

    synchronized void joinRoom(String hostIp, int port, String playerName, String modTitle) {
        leaveRoom();
        this.localName = (playerName != null && !playerName.trim().isEmpty()) ? playerName.trim() : "Commander";
        this.modName = modTitle != null ? modTitle : "";
        this.isHost = false;
        this.inRoom = true;
        this.mySlotIndex = -1;
        final String targetIp = hostIp.trim();
        final int targetPort = (port > 0 && port <= 65535) ? port : LanLobbyProtocol.TCP_ROOM_PORT;

        guestRecvThread = new Thread(() -> {
            try {
                Socket s = new Socket();
                s.setTcpNoDelay(true);
                s.connect(new InetSocketAddress(targetIp, targetPort), 5000);
                synchronized (LanLobbyManager.this) {
                    if (!inRoom) {
                        s.close();
                        return;
                    }
                    guestSocket = s;
                    guestWriter = new BufferedWriter(new OutputStreamWriter(s.getOutputStream(), StandardCharsets.UTF_8));
                }
                sendGuestLine(LanLobbyProtocol.encodeHello(localName, modName));
                BufferedReader br = new BufferedReader(new InputStreamReader(s.getInputStream(), StandardCharsets.UTF_8));
                String line;
                while (inRoom && (line = br.readLine()) != null) {
                    if (line.startsWith("WELCOME|")) {
                        String[] f = LanLobbyProtocol.splitFields(line);
                        if (f.length >= 2) mySlotIndex = parseInt(f[1], -1);
                    } else if (line.startsWith("STATE|")) {
                        LanLobbyProtocol.RoomSettings rs = new LanLobbyProtocol.RoomSettings();
                        LanLobbyProtocol.RoomSlot[] sl = new LanLobbyProtocol.RoomSlot[8];
                        if (LanLobbyProtocol.decodeState(line, rs, sl)) {
                            synchronized (LanLobbyManager.this) {
                                roomSettings = rs;
                                System.arraycopy(sl, 0, roomSlots, 0, 8);
                            }
                            final int myIdx = mySlotIndex;
                            main.post(() -> listener.onRoomState(rs, sl, myIdx, false));
                        }
                    } else if (line.startsWith("CHAT|")) {
                        String[] f = LanLobbyProtocol.splitFields(line);
                        if (f.length >= 3) {
                            final String snd = f[1], txt = f[2];
                            main.post(() -> listener.onRoomChat(snd, txt));
                        }
                    } else if (line.startsWith("KICK|")) {
                        String[] f = LanLobbyProtocol.splitFields(line);
                        final String reason = f.length >= 2 ? f[1] : "Removed by host";
                        main.post(() -> listener.onRoomKicked(reason));
                        break;
                    } else if (line.startsWith("LAUNCH|")) {
                        final LanLobbyProtocol.LaunchPayload payload = LanLobbyProtocol.decodeLaunch(line);
                        if (payload != null) {
                            main.post(() -> listener.onRoomLaunch(payload));
                        }
                    }
                }
            } catch (Throwable t) {
                if (inRoom) {
                    main.post(() -> listener.onRoomError("Connection failed: " + t.getMessage()));
                }
            } finally {
                closeGuestSocket();
            }
        }, "LanGuestTcp");
        guestRecvThread.setDaemon(true);
        guestRecvThread.start();
    }

    private void sendGuestLine(String line) {
        final BufferedWriter w = guestWriter;
        if (w == null) return;
        new Thread(() -> {
            try {
                synchronized (w) {
                    w.write(line);
                    w.write('\n');
                    w.flush();
                }
            } catch (Throwable ignored) {
            }
        }, "LanGuestSend").start();
    }

    synchronized void updateHostState(LanLobbyProtocol.RoomSettings settings, LanLobbyProtocol.RoomSlot[] slots) {
        if (!isHost || !inRoom) return;
        this.roomSettings = settings.copy();
        for (int i = 0; i < 8; ++i) {
            if (slots[i] != null) this.roomSlots[i] = slots[i].copy();
        }
        notifyRoomStateAndBroadcast();
    }

    void sendMySlotUpdate(int sidePos, int colorPos, int startPos, int teamPos) {
        if (!inRoom || mySlotIndex < 0) return;
        if (isHost) {
            synchronized (this) {
                if (startPos > 0) {
                    for (int k = 1; k < 8; ++k) {
                        if (roomSlots[k] != null && roomSlots[k].startPos == startPos) {
                            roomSlots[k].startPos = 0;
                        }
                    }
                }
                roomSlots[0].sidePos = sidePos;
                roomSlots[0].colorPos = colorPos;
                roomSlots[0].startPos = startPos;
                roomSlots[0].teamPos = teamPos;
                notifyRoomStateAndBroadcast();
            }
        } else {
            sendGuestLine(LanLobbyProtocol.encodeSlotUpdate(mySlotIndex, sidePos, colorPos, startPos, teamPos));
        }
    }

    void setReady(boolean ready) {
        if (!inRoom || mySlotIndex < 0 || isHost) return;
        sendGuestLine(LanLobbyProtocol.encodeReady(mySlotIndex, ready));
    }

    void sendMyHash(String contentHash) {
        if (!inRoom || mySlotIndex < 0 || isHost) return;
        sendGuestLine(LanLobbyProtocol.encodeHash(mySlotIndex, contentHash != null ? contentHash : ""));
    }

    void sendRoomChat(String text) {
        if (!inRoom || text == null || text.trim().isEmpty()) return;
        if (isHost) {
            broadcastRoomChat(localName, text.trim());
        } else {
            sendGuestLine(LanLobbyProtocol.encodeChat(localName, text.trim()));
        }
    }

    void kickSlot(int slotIndex) {
        if (!isHost || slotIndex <= 0 || slotIndex >= 8) return;
        GuestConn target = null;
        synchronized (guests) {
            for (GuestConn g : guests) {
                if (g.slotIndex == slotIndex) {
                    target = g;
                    break;
                }
            }
        }
        if (target != null) {
            target.send(LanLobbyProtocol.encodeKick("Kicked by host"));
            target.closeQuietly();
        }
    }

    List<String> getConnectedHumanIps() {
        List<String> out = new ArrayList<>();
        synchronized (this) {
            for (int i = 0; i < 8; ++i) {
                LanLobbyProtocol.RoomSlot s = roomSlots[i];
                if (s != null && (s.type == LanLobbyProtocol.SLOT_HOST || s.type == LanLobbyProtocol.SLOT_HUMAN)
                        && s.ip != null && !s.ip.isEmpty() && !out.contains(s.ip)) {
                    out.add(s.ip);
                }
            }
        }
        return out;
    }

    int countActiveHumans() {
        int c = 0;
        synchronized (this) {
            for (int i = 0; i < 8; ++i) {
                if (roomSlots[i] != null && (roomSlots[i].type == LanLobbyProtocol.SLOT_HOST
                        || roomSlots[i].type == LanLobbyProtocol.SLOT_HUMAN)) {
                    ++c;
                }
            }
        }
        return c;
    }

    void broadcastLaunch(LanLobbyProtocol.LaunchPayload payload) {
        if (!isHost) return;
        String line = LanLobbyProtocol.encodeLaunch(payload);
        synchronized (guests) {
            for (GuestConn g : guests) g.send(line);
        }
    }

    private void broadcastRoomChat(String sender, String text) {
        String line = LanLobbyProtocol.encodeChat(sender, text);
        synchronized (guests) {
            for (GuestConn g : guests) g.send(line);
        }
        main.post(() -> listener.onRoomChat(sender, text));
    }

    private void notifyRoomStateAndBroadcast() {
        final LanLobbyProtocol.RoomSettings rs = roomSettings.copy();
        final LanLobbyProtocol.RoomSlot[] copy = new LanLobbyProtocol.RoomSlot[8];
        for (int i = 0; i < 8; ++i) copy[i] = roomSlots[i].copy();
        String wire = LanLobbyProtocol.encodeState(rs, copy);
        synchronized (guests) {
            for (GuestConn g : guests) g.send(wire);
        }
        final int idx = mySlotIndex;
        final boolean host = isHost;
        main.post(() -> listener.onRoomState(rs, copy, idx, host));
    }

    synchronized void leaveRoom() {
        if (inRoom && !isHost && guestWriter != null) {
            try {
                guestWriter.write("BYE\n");
                guestWriter.flush();
            } catch (Throwable ignored) {
            }
        }
        inRoom = false;
        isHost = false;
        mySlotIndex = -1;
        if (serverSocket != null) {
            try {
                serverSocket.close();
            } catch (Throwable ignored) {
            }
            serverSocket = null;
        }
        synchronized (guests) {
            for (GuestConn g : guests) g.closeQuietly();
            guests.clear();
        }
        closeGuestSocket();
    }

    private void closeGuestSocket() {
        Socket s = guestSocket;
        guestSocket = null;
        guestWriter = null;
        if (s != null) {
            try {
                s.close();
            } catch (Throwable ignored) {
            }
        }
    }

    void shutdown() {
        leaveRoom();
        discoveryRunning = false;
        if (udpSocket != null) {
            try {
                udpSocket.close();
            } catch (Throwable ignored) {
            }
            udpSocket = null;
        }
        releaseMulticastLock();
    }

    private void acquireMulticastLock() {
        try {
            WifiManager wm = (WifiManager) appContext.getSystemService(Context.WIFI_SERVICE);
            if (wm != null && multicastLock == null) {
                multicastLock = wm.createMulticastLock("ra2native_lan");
                multicastLock.setReferenceCounted(false);
                multicastLock.acquire();
            }
        } catch (Throwable ignored) {
        }
    }

    private void releaseMulticastLock() {
        try {
            if (multicastLock != null && multicastLock.isHeld()) multicastLock.release();
        } catch (Throwable ignored) {
        }
        multicastLock = null;
    }

    private static int parseInt(String s, int def) {
        try {
            return Integer.parseInt(s.trim());
        } catch (Exception e) {
            return def;
        }
    }
}
