#pragma once
// The rows of GEN, KEY, DFN and DFL on the main screen. MSG's is message_row.hpp.
#include "../display.hpp"
#include "../knob_jobs.hpp"

namespace ox {
Buttons gen_row(Display& display);
Buttons key_row(Display& display, KnobJobs& knob);
Buttons noise_row(Display& display, KnobJobs& knob);   // DFN
Buttons filter_row(Display& display, KnobJobs& knob);  // DFL
}  // namespace ox
