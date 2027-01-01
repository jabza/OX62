# The screen

`ox62-display` draws everything and turns presses into requests. It keeps no rules about the radio: every fact comes from a service, every wish goes to one, and when a service says no, its sentence is shown as it is. Everything happens on one thread and nothing waits. A screen shows what it knows until an answer comes, and a service that starts late or again is asked again by itself.

## Writing a screen

A screen is a class in `src/display/screens`. It says what is on it, and that is all: `update()` runs before the next picture whenever something changed, and a part that is told the same again costs nothing. `memories.cpp` is a whole app to copy from. This one is complete too:

```cpp
class Heard : public Screen {
public:
    explicit Heard(Display& d)
        : Screen(d, {"heard"}), frame_(root), list_(root, {{28, Column::left, 300}}, app_box()) {}

    void update() override {
        list_.empty(tr("Nothing heard yet."), "");
        list_.show(heard_.rows(), [this](int i) {
            const std::string call = field(heard_.row(i), "call", "");
            return Row{.cells = {call}, .key = call};
        });
        frame_.show({.title = tr("Heard"), .count = tr("{1} heard", {std::to_string(heard_.rows())})});
    }
    Buttons buttons() override {
        const auto id = field(heard_.row(list_.chosen()), "id", int64_t(0));
        return {Button(tr("Delete"), "",
                       [this, id](const Press&) { change("Logbook", "heard_delete", {{"id", id}}); })};
    }
    std::optional<Button> choice() override {
        if (list_.chosen() < 0) return Button();
        const double hz = field(heard_.row(list_.chosen()), "hz", 0.);
        return Button(tr("Listen to"), mhz(hz),
                      [this, hz](const Press&) { listen("Radio", "tune", {{"hz", hz}}); });
    }
    bool turn(const Turn& turn) override { return turn.knob == Knob::outer && list_.turn(turn.clicks); }

private:
    AppFrame frame_;
    List list_;
    Look heard_{display.services, "Logbook", "heard", [this] { changed(); }};
};
```

- **An app** gets its function in `screens.hpp` and in its line of `apps_menu.cpp`, which ends with the service it can't do without. Its tile is there from then on, and `have_app("scanner")` says so to the others: no button and no word is about an app that isn't built. Its other levels stay in its own file: `display.open(std::make_unique<Page>(display))` puts one on top, `display.back()` takes it away. APP, GEN and the other front buttons close them all by themselves. A level that is about something that is over can go back in its own `update()`.
- **What is chosen** has its own button: `choice()` says what a press of the double knob does with it, and the same thing stands on the middle button where one of the five is free. A screen with no other button has it on button 1. A button that can't be used now is there all the same, dimmed, so none of them moves while the screen is open. Never a hint about the knob in words.
- **Rows that come and go:** give each `Row` a `key`: its id, its callsign, never its number. The chosen one then stays chosen, and the others glide to make room. Where rows come in by themselves, tell the `List` at which end the newest is: `List::Newest::top` or `bottom`. Another filter, order or mode is another list: `show()` takes a name for it, and nothing glides. Text that grows is a `GrowingText`.
- **Knowing:** `Look` is what a service says, always the newest, and `field()` reads from it safely. A list that can be longer than one answer is a `LongLook`: it comes in parts of 200. What several screens need is in `display.known`. Settings: `display.services.setting("radio.volume", 30)` and `.set(name, value)`; the new value counts at once.
- **Asking:** `listen`, `change` and `send`, named after the doors in `services.md`. `send` wants the `Press` that began it, and one from the web page that may not send gets no further. So hand the press on, never make one.
- **Borrowing the radio:** `borrow({{"why", "scanner"}})`. It is given back when the screen closes, however it closes.
- **Typing:** `ask_text(display, {.title = ..., .done = ...})`. With a real keyboard the keys on the screen go, and nothing else changes. A key you give another job when it's held needs `has_hold()`.
- **Something is coming in**, a picture or a chart: `keeps_awake()` is true, and the rain waits.
- **Telling:** `display.say(...)` is a message that goes by itself, and with the screen it's about when another opens; `say_anywhere(...)` is for news of the radio itself. It lies over what isn't being read: a screen with keys to type on says with `message_foot()` that it ends above them. `display.ask(Card)` is a question. A button that can't be used now: `.cannot(tr("Finish moving first."))`, which a press then says.
- **Words** go through `tr("{1} of {2}", {...})`. Numbers: `dial`, `mhz`, `span`, `number`.
- **Places** are dots of the 800 x 480 screen, and text is placed by the middle of its capitals. Words in the middle of something have the same space on both sides, counted in what's drawn of them, not in the cells of their letters. Rows go from x 12 to 788 and a list from 15 to 785, on every screen. Colours and letters have names (`Colour::accent`, `Role::list`) and never a value, or the other two themes go wrong.

## The parts

| File | What |
|---|---|
| `around` | the three top panels, the frequency bar and the five buttons. They're always there: a screen only says which of them stay |
| `frame`, `list` | the window of an app, and a list with columns, marks, flags and headings. Only the rows on the screen exist |
| `growing_text` | text that grows at its end: Morse, RTTY, PSK, Olivia |
| `glide` | how fast all of these make room for something new |
| `rows` | a row of Settings with its choices, switch or slider, headings, tiles, the path above a page |
| `cards` | messages, questions, progress and codes, through `say` and `ask` |
| `typing` | a text box and the step marks |
| `screens/keyboard`, `screens/number_pad` | typing: `ask_text`, `ask_number`, `find_town` and `go_to_frequency` open them, and `done` gets what was typed. `text_entry` and `town_entry` are the same boxes with their keys for a screen of your own |
| `notices` | what the radio tells by itself: a part that restarted or keeps stopping, the antenna, the tuner, a Morse key that's stuck, the battery |
| `jobs` | the cards for what System is busy with while you wait: the router's button, the clock from a time station, writing the radio firmware |
| `left_alone`, `rain` | what happens when nobody touches the radio: less light, the Matrix rain, dark |
| `map`, `graph` | the world with day and night, and charts |
| `signals`, `tuning` | the spectrum and waterfall in 2D and 3D in any box, the scale, the band strip, the two knob lines. `signals_look` reads how they look from Settings |
| `marks`, `morse_box`, `sound_view` | what lies on the signals: names at their frequencies, the words of Morse, and a picture of the sound |
| `knob_jobs` | what the double knob changes on the main screen. `filter_knob` and `memory_steps` are the two that take more than a number |
| `wished`, `minute` | a value a knob goes on from while its service hasn't answered yet, and what something was over the last minute |
| `draw` | what all of them are made of: `Canvas`, and `Drawn<T>`, which draws a plain struct when it changes |

`tests/display/parts.cpp` shows each of them in use. Colours are in `data/theme-tokens.json` (then `tools/display/make_theme.py`), icons and fonts are made in `tools/display`.

## Settings

A setting is a line in `data/settings.json`, and nothing more: its page, its row, what is inside it and how it may be changed all come from there. `services.md` has the fields. Code is only needed for two things:

- **What a service says in a row** ("2 devices", "1 day old"): a function in `screens/look_words.cpp`, under the setting's name.
- **What a row opens** that isn't more rows, a list, the keyboard or the number pad: a word for `opens`, and its function in `screens/setting_actions.cpp`. A list in there is a `SettingsList`, facts are a `show_card()`.

`setting_values` knows what a row says, whether it can be changed now and from where; `setting_rows` draws the rows and turns the knob into changes; `settings` puts them on pages. `open_app("settings", "morse.menu")` opens one page from anywhere, and Back returns.

What lets the radio send more has `at_radio`, and `may()` refuses it to somebody at the web page. Every deed goes through `set()` or `act()`, also the one on a card, so a question asked at the radio can't be answered from the page.

## Where a press goes

What the services have said counts first, so a screen never acts on a row that is gone. Then an open question, the screen in front, and last what the button does on the radio anyway (`radio_keys.cpp`). The big knob always tunes and the volume knob always does volume. Up to a second is a press; a button with something under hold acts when it comes up. A button called Stop, and any other with `stops`, works while the buttons are locked and with the screen dark, as soon as the finger comes down. One that ends sending has the looks `danger` or `waits`: Esc presses it too, and for half a second afterwards nothing else that comes on the same button can be pressed, so that a second press doesn't send again. After one of the six front buttons, such as APP, that's over: what comes then is meant.

## On a computer

`tests/run-here.sh build` shows the screen in a window, on the pretend radio. The same keys work on a keyboard plugged into the radio.

| Key | Is | Key | Is |
|---|---|---|---|
| F1 to F5 | the five buttons | Alt+A, C, S | AM, CW, SSB |
| F6 to F11 | GEN, APP, KEY, MSG, DFN, DFL | Alt+V, T, F | A/B, ATU, FST |
| Page Up, Page Down | BAND + and - | Alt+K | the volume knob, pressed |
| Up and down, left and right | outer ring, inner ring | Enter, Esc | press the double knob, one level back |
| Right Ctrl | talk | Print Screen | a screenshot, like holding GEN |

The mouse wheel is the big knob; with Shift the volume, Ctrl the outer ring, Alt the inner ring. A click presses the double knob.

## Pictures

```
tests/display/screen.py build/src/display/ox62-display /tmp/pictures --theme xiegu "press app" "press knob" "picture memories"
```

It runs Display without a screen, on pretend services. What they say is in `tests/display/answers`, one file each: keep them as `services.md` has it. The clock and everything that moves by itself stands still, and lists don't glide unless you ask for it. `screen.py --help` has the commands.

`ctest -R display` tests what presses do (`screen_test.py`, the main screen in `main_test.py`, what appears around the apps in `around_test.py`, Broadcasts in `broadcasts_test.py`, Settings and the first switch-on in `settings_test.py`, slow cards, late answers and nonsense in `tough_test.py`, and by the dots that are drawn, that everything is neat: `neat_test.py`, and `neat_apps_test.py` for Broadcasts, Logbook and Settings) and compares pictures in all three themes with those in `tests/display/kept` (`pictures_test.py`). When one differs it prints where, and saves the kept one, the new one and the difference. Look at it. If the new one is right, run it again with `--keep`.

A new screen needs: a test for each button and each refusal, one with its service gone, and a picture in every theme that you have looked at, beside the design's.
