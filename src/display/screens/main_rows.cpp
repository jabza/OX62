#include "main_rows.hpp"

#include "../words.hpp"
#include "save_memory.hpp"
#include "screens.hpp"

namespace ox {
using Is = ButtonLook::Is;
using Job = KnobJobs::Job;

static Button a_switch(Display& display, const char* title, const char* setting) {
    const bool on = display.services.setting(setting, false);
    return Button(tr(title), on,
                  [&display, setting, on](const Press&) { display.services.set(setting, !on); });
}

// A press gives its number to the inner ring.
static Button a_number(KnobJobs& knob, Job job) {
    Button button(knob.name(job), knob.value(job), [&knob, job](const Press&) { knob.pick(job); });
    if (knob.has(job)) button.looks(Is::chosen);
    return button;
}

Buttons gen_row(Display& display) {
    const auto& services = display.services;
    const auto set = [&display](const char* name, json value) {
        return [&display, name, value](const Press&) { display.services.set(name, value); };
    };
    const std::string agc = services.setting("radio.agc", "auto");
    const char* speed = agc == "slow" ? "Slow" : agc == "fast" ? "Fast" : agc == "off" ? "Off" : "Auto";
    Button first(tr("AGC"), tr(speed), set("radio.agc", next_agc(agc)));
    if (agc == "off") first.looks(Is::off);
    const bool deep = services.setting("display.waterfall", "2d") == "3d";
    return {std::move(first), a_switch(display, "PRE", "radio.pre"), a_switch(display, "ATT", "radio.att"),
            Button(tr("Waterfall"), deep ? tr("3D") : tr("2D"), set("display.waterfall", deep ? "2d" : "3d")),
            Button(tr("Memory"), tr("Save VFO"), [&display](const Press&) {
                save_memory(display);
            }).looks(Is::off)};
}

Buttons key_row(Display& display, KnobJobs& knob) {
    Button chat;
    if (have_app("morse"))
        chat =
            Button(tr("Chat"), tr("Open"), [&display](const Press&) { display.open_app("morse", "chat"); });
    return {a_number(knob, Job::speed), a_number(knob, Job::tone), std::move(chat),
            a_number(knob, Job::tone_volume), a_number(knob, Job::break_in)};
}

Buttons noise_row(Display& display, KnobJobs& knob) {
    const auto lit = [&](const char* title, const char* setting) {
        Button button = a_switch(display, title, setting);
        if (button.is == Is::plain) button.looks(Is::chosen);
        return button;
    };
    return {lit("Noise reduction", "radio.nr"), a_number(knob, Job::nr_strength),
            lit("Noise blanker", "radio.nb"), a_number(knob, Job::nb_strength), lit("Notch", "radio.notch")};
}

Buttons filter_row(Display&, KnobJobs& knob) {
    Buttons row;
    const auto presets = knob.filter.presets();
    for (size_t i = 0; i < presets.size(); ++i)
        row[i] = Button(presets[i].name, span(presets[i].width_hz), [&knob, n = int(i) + 1](const Press&) {
                     knob.filter.use(n);
                 }).looks(presets[i].on ? Is::chosen : Is::off);
    row[3] = a_number(knob, Job::width);
    row[4] = a_number(knob, Job::shift);
    if (!knob.filter.can_shift()) row[4].cannot(tr("The filter has to stay centred on the signal."));
    return row;
}
}  // namespace ox
