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
#define DISTRHO_PLUGIN_HAS_UI           0
#define DISTRHO_PLUGIN_IS_RT_SAFE       1
#define DISTRHO_PLUGIN_NUM_INPUTS       0
#define DISTRHO_PLUGIN_NUM_OUTPUTS      2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT  1
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT 0
#define DISTRHO_PLUGIN_WANT_TIMEPOS     1
#define DISTRHO_PLUGIN_VST3_CATEGORIES  "Instrument|Tools"

#endif
