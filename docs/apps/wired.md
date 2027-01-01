# A network cable

**Its reason:** internet by cable, for a radio in a place where Wi-Fi is weak, or where Wi-Fi isn't wanted.

It needs a USB network adapter in the HOST socket. You plug it in and it works. There is nothing to set.

Decided by the owner on 31 December: "support wired internet". **Nothing here has been tried on a real X6200 with OX62.** What was tried, and how, is in section 9.

## 1. What it does

| You | The radio |
|---|---|
| plug in a cable that leads to the internet | uses it at once. Wi-Fi stays joined, as a spare |
| pull the cable out, or the adapter | is back on Wi-Fi by itself |
| plug the cable into a computer that has no internet to give | can be reached from that computer. The internet stays with Wi-Fi |
| plug it into a computer that gives no address either | takes an address itself after a moment. The computer still finds `x6200.local` |
| have a router that loses its line | goes back to Wi-Fi within about 5 minutes, and to the cable again when it works |
| have no Wi-Fi at all | uses the cable, whatever it leads to |

**How it knows:** through a cable, and only then, the radio asks one small web page of Cloudflare whether it's there: when the cable goes in, and every 5 minutes after that. The question holds nothing about you or the radio. Until the answer comes, Wi-Fi keeps the internet, so it's never away while you plug a cable in. A radio that only has Wi-Fi never asks.

**What is different from OpenX6X00:** that one switches Wi-Fi off while a cable is in, and goes by whether the other end calls itself a router. So a computer that does that without having internet takes the internet away. And a computer that gives no address needs one typed in by hand. Both are gone here.

## 2. Which adapters

| Chip | In which adapters |
|---|---|
| Realtek RTL8152, 8153, 8155, 8156 | most of what is sold: 100 Mbit/s, 1 and 2.5 Gbit/s, and most USB-C docks |
| ASIX AX88772, AX88178, AX88179 | the other well-known kind |
| any that follows the USB standard for network adapters (CDC Ethernet, NCM) | several others, and small computers like a Raspberry Pi that act as an adapter |

A plain 100 Mbit/s adapter is the best choice. It's more than the radio can use, and it takes the least power.

**An Android phone can share its internet over a USB cable too.** It costs one small driver and nothing else, so it's in: "USB tethering" on the phone, and the radio treats it as a network cable. The phone charges from the radio meanwhile, which costs battery. An iPhone can't do it: that needs an extra program that pairs with the phone. Its hotspot over Wi-Fi works with both.

## 3. The HOST socket's power

- **One hungry device at a time.** A network adapter is one, and so is the WR12. For two, use a USB hub with its own power supply.
- With OpenX6X00 on a real X6200, a network adapter and a WR12 on one HOST socket didn't go together: the other device dropped out the moment the WR12 left its bypass.
- What an adapter takes from the battery hasn't been measured.
- **The receiver may hear it.** Network adapters and their cables are known for noise on the ham bands. A short cable, or a clip-on ferrite ring at the radio's end, helps. Noise finder shows whether it's this: pull the cable out while it runs.

## 4. The icon

The row of small icons at the top stays as it is: six places. **A plug takes the Wi-Fi icon's place while the internet comes through the cable.** Otherwise the place belongs to Wi-Fi, as now.

| | Wi-Fi joined | Wi-Fi not joined |
|---|---|---|
| The cable carries the internet | plug | plug |
| A cable without internet | Wi-Fi | plug, when the other end calls itself a router. Else Wi-Fi, dark |
| No cable | Wi-Fi | Wi-Fi, dark |

The Wi-Fi button in the apps menu stays about Wi-Fi: the network's name, or "Cable" when there is no Wi-Fi but a cable.

## 5. Settings

Connect, Networks has three rows (Wi-Fi, Hotspot, Network) and the page is full. **No row is added there.** Inside **Network ›** there is one more line, which only tells you something:

```
+------------------------------------------------------------------------------+
|  Network                                                                     |
|                                                                              |
|  Radio name                                                          x6200   |
|  Cable                                                           Connected   |
|  Wi-Fi address                                                   Automatic   |
|  Cable address                                                   Automatic   |
|  IP address                                                   192.168.1.60   |
|  Gateway                                                              None   |
|  Name server                                                     Automatic   |
|                                                                              |
|  For a network adapter in the HOST socket                                    |
+---------------+---------------+--------------+---------------+---------------+
```

| Cable says | When |
|---|---|
| No adapter | nothing in the HOST socket that is a network adapter |
| Not plugged in | an adapter, but no cable in it, or the other end is off |
| Connecting... | getting an address, or finding out whether there is internet: 1 or 2 seconds, and up to 25 when there isn't any |
| Connected | it leads to the internet |
| No internet | it works, and leads to a computer or a network without internet |

**The settings that are there already all stay:**

| Setting | Is it clear? |
|---|---|
| Cable address | Its help changes to the same words as Wi-Fi address: "Leave on Automatic unless you know you need it". The old one, "For a network cable, with a USB adapter", now belongs to Cable |
| IP address | On Automatic it shows the live one: with both, the one the internet comes through |
| Gateway, Name server | Stay. By hand, leave Gateway empty for a cable that only goes to a computer |

- **Cable address belongs to the socket**, so it's the same for any adapter you plug in.
- **Only one of the two can be By hand**, because there is one IP address to type in, and two connections with the same one don't work. The spec said so already, but nothing saw to it. Now setting one to By hand puts the other back to Automatic.
- There is no switch to turn the cable off, and none for which goes first. Pulling the plug does the first, and nobody should need the second.

## 6. What the radio says

| When | Words |
|---|---|
| A cable goes in and leads to the internet | "Connected by cable." |
| It goes in and doesn't | "The cable works, but there's no internet on it." |
| Changing IP address and the like on Automatic | "Set an address to By hand first." (as now) |
| First switch-on, Wi-Fi step, and the cable leads to the internet | "You're connected by cable, so you don't need Wi-Fi." (as now) |

Each once, after plugging in. Nothing is said:

- when the cable was in already when the radio started;
- when you pull it out: you know that, and the icon shows Wi-Fi again;
- when the router loses its line later on. The radio doesn't say so for Wi-Fi either.

A cable without internet doesn't end the Wi-Fi step of first switch-on, as you do need Wi-Fi then.

## 7. The ways in

**What works on Wi-Fi at home works on the cable, and nothing more is open.**

| | Over the cable |
|---|---|
| `x6200.local` | The same name, by cable, by Wi-Fi or both at once. Also straight into a computer without a network |
| Web page | The same, with the same six-digit code. A device you let in over Wi-Fi is still let in |
| MCP | The same, and the same connections |
| SSH | The same, off until you turn it on |
| Away from home | The same. When the internet moves from Wi-Fi to the cable or back, the tunnel may be gone for a moment and comes back by itself |

- **Who may come in:** the web page, MCP and SSH only answer addresses that exist inside a home (`maps/rights.md`, "In: home"), and a cable straight into a computer counts as one. So even with a cable straight into the provider's modem, nobody on the internet can open them. That is the same rule as on Wi-Fi, set for each service, so there is no firewall to add.
- **The hotspot ends at the radio.** NetworkManager passes on what comes in from the hotspot. That did no harm while Wi-Fi was the only connection, but with a cable in, whoever is on the hotspot could reach your home network. This is switched off, in both directions.
- **SmartCW**, a Morse keyer with a small network of its own on its USB cable, isn't taken for a network adapter.

"You'll lose this page. Turn Wi-Fi off?" (`settings.md` 5.1) is only asked when that page came in over Wi-Fi.

## 8. How it's built

- **NetworkManager does all of it**, with a few lines in its settings file and no program of ours. It has the internet check, and a list of what goes first: a cable with internet, then Wi-Fi, then a cable without.
- **The System service** only looks: Look `network` gets two more fields.

| Field | Values |
|---|---|
| `internet` | "cable", "wifi" or "": which connection the radio uses for the internet. The icon goes by this |
| `cable_state` | "none", "unplugged", "connecting", "no_internet" or "connected": the line in Settings, and first switch-on |

`cable` (is there one with an address) and `cable_address` stay as they are.

- **The drivers are modules**, so they take memory only while an adapter is in. On the card they take 0.5 MB together.

| Driver | On the card | In memory while in use |
|---|---|---|
| Realtek RTL8152 to 8156 (`r8152`, with `mii`) | 123 KB, and 17 KB of Realtek's own files | 93 KB |
| ASIX 100 Mbit/s and older gigabit (`asix`) | 41 KB, and 253 KB of helpers | about 150 KB |
| ASIX gigabit (`ax88179_178a`) | 24 KB | 37 KB |
| CDC Ethernet | 14 KB | 25 KB |
| CDC NCM | 28 KB | 42 KB |
| RNDIS, for phones | 12 KB | 31 KB |

## 9. What was tried, and what wasn't

**Tried on a PC**, in a small Linux of its own (6.18.71) with the real NetworkManager 1.58.1 and OX62's own settings file. The cables are pretend ones, and there is no Wi-Fi in it: a second cable stands in for Wi-Fi, with Wi-Fi's place in the order. `os/tests/cable/run` does it again.

| What | What happened |
|---|---|
| Only Wi-Fi | It joins, and nobody is asked about the internet |
| A cable goes in | The internet is on the cable after less than a second, and was never away |
| The cable comes out, or the adapter | Back on Wi-Fi after about 2 seconds |
| A computer without internet | An address after 0.3 seconds, and the internet stays on Wi-Fi |
| A computer that gives no address | The radio takes one of its own, keeps it, and the computer reaches it |
| The router loses its own line | Off the cable after 25 seconds, as the test asks every 5 seconds. The radio asks every 5 minutes, so there it takes that long |
| A phone on the hotspot | It reaches the radio, and nothing behind the cable |

The System service was tried on the same NetworkManager too: the line in Settings, the messages, an address set by hand, and another adapter that gets the same address. "Connected by cable." came after 3 seconds, and "The cable works, but there's no internet on it." after 25.

The drivers were built for the radio's processor, and their sizes above are measured on those files. The memory is their size once loaded, without what they keep for packets.

**Only a real X6200 can show:**

- that these drivers work with real adapters in the HOST socket, and how fast they are;
- how much power an adapter takes, and whether the receiver hears it;
- an adapter behind a hub with a keyboard or a WR12 beside it. That USB port can only talk to a few devices at once;
- a phone sharing its internet;
- that `x6200.local` stays the same name when the cable and Wi-Fi are in the same home;
- how long the tunnel for Away from home needs when the internet moves.
