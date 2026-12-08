#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "RackBridge"
#define DISTRHO_PLUGIN_NAME    "RackBridge Send"
#define DISTRHO_PLUGIN_URI     "urn:rackbridge:send"
#define DISTRHO_PLUGIN_CLAP_ID "rackbridge.send"

#define DISTRHO_PLUGIN_BRAND_ID  RkBr
#define DISTRHO_PLUGIN_UNIQUE_ID RkSn

// Ableton Live only hosts VST instruments and audio effects (not VST MIDI effects),
// so this is an instrument with a silent stereo output that sits on a MIDI track.
#define DISTRHO_PLUGIN_IS_SYNTH         1
#define DISTRHO_PLUGIN_HAS_UI           1
#define DISTRHO_PLUGIN_IS_RT_SAFE       1
#define DISTRHO_PLUGIN_NUM_INPUTS       0
#define DISTRHO_PLUGIN_NUM_OUTPUTS      2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT  1
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT 0
#define DISTRHO_PLUGIN_WANT_TIMEPOS     1
#define DISTRHO_PLUGIN_VST3_CATEGORIES  "Instrument|Tools"

// The window reads the Vessel list and Touch Panel layout straight from the plugin
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1
// The chosen Vessel is saved with the Live set
#define DISTRHO_PLUGIN_WANT_STATE       1
#define DISTRHO_PLUGIN_WANT_FULL_STATE  1
// Touches on the Pi's screen move Live's "Touch N" parameters
#define DISTRHO_PLUGIN_WANT_PARAMETER_VALUE_CHANGE_REQUEST 1

#define DISTRHO_UI_USE_NANOVG           1
#define DISTRHO_UI_USER_RESIZABLE       1
#define DISTRHO_UI_FILE_BROWSER         0
#define DISTRHO_UI_DEFAULT_WIDTH        820
#define DISTRHO_UI_DEFAULT_HEIGHT       560

#endif
