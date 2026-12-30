#pragma once
#include <stddef.h>
#include <stdint.h>

// The 3D printer's side of the "3D-Drucker" app (3.2.0): what a Bambu Lab printer in the same
// network is doing, read from the printer itself. No cloud and no account: the printer offers its
// state over MQTT (TLS, port 8883) to whoever knows the access code on its display.
//
// It only ever listens. The one thing it sends besides the handshake is the request for the full
// state after connecting; nothing here can start, stop or change a print.
namespace drucker {

enum Job : uint8_t { IDLE, PREPARE, RUNNING, PAUSE, FINISH, FAILED };
struct Tray { uint32_t rgb; char type[14]; bool there, colored; };
constexpr int UNITS = 4;
struct State {
    Job      job;
    bool     known;                                          // the printer has said what it does
    int      percent, remain, layer, layers, stage;   // remain: minutes; stage: the printer's own number
    float    nozzle, nozzleTo, bed, bedTo;
    int8_t   fanPart, fanAux;                                // percent, -1 not said
    char     name[72];
    uint8_t  unitId[UNITS]; int units;
    Tray     tray[UNITS][4], ext;
    int      nowUnit, nowTray;                               // in use: a unit's id and tray; 254 = the external spool, 255 = none
    uint32_t error;
    uint32_t atMs;                                           // when it last said anything
};

void begin();                                                // loads the settings
void get(State &out);
uint32_t seq();                                              // counts up with every change
const Tray *inUse(const State &s);                           // the filament being printed, or nullptr
bool printing();                                             // a job is running, being prepared or paused
void poke();                                                 // somebody opened the page: try the printer now, not in a minute
bool silent();                                               // nothing heard for a while: the figures are old
void setShown(bool on);                                      // the owner's switch: off = no connection at all
const char *stageText(const State &s, bool de);              // "Filamentwechsel", or "" while plainly printing
bool stagePaused(int stage);

// The web page's half.
enum Say { SAY_NOT_SET, SAY_OFF, SAY_CONNECTING, SAY_OK, SAY_UNREACHABLE, SAY_CODE, SAY_NO_SERIAL, SAY_SILENT, SAY_RADIO };
Say  say();
void config(char *ip, size_t n, bool &hasCode, char *serial, size_t m);   // serial: the owner's entry, else what the printer said
void configure(const char *ip, const char *code, const char *serial);     // code "" keeps the one there is

// The network task's half.
void service();                                              // one look at the connection; returns within moments
void pause(const char *forWhom);                             // give the connection and its memory back; it returns by itself
bool feed(const char *json, size_t n);                       // a report as if the printer had sent it (?orb printer)
void demo(int as);                                           // nothing from the real printer until 0; else say() is as - 1
}
