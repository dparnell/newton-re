/*
	File:		host/HostSettings.cpp

	Contains:	The Host preferences panel's settings (HostSettings.h).
*/

#include "Colour.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HostSettings.h"
#include "HostFontProvider.h"
#include "HostFonts.h"
#include "HostWindow.h"
#include "HostQuickSheet.h"
#include "hal/host/HostIRChip.h"
#include "hal/host/HostCellular.h"
#include "hal/host/HostSerialChip.h"
#include "hal/host/HostGPS.h"
#include "HALOptions.h"
#include "NewtWorld.h"
#include "Animate.h"			// gHostNoViewEffects
#include "Frames.h"
#include "ObjectHeap.h"
#include "Interpreter.h"
#include "Compiler.h"
#include "NativeFunctions.h"
#include "NewtonExceptions.h"
#include "RSSymbols.h"

extern const char gHostSettingsSource[];		// HostSettings.ns (HostSettingsSource.cpp, generated)

static char	gLanPeer[96] = "lan";				// beaming over the network on: the LAN medium
static char	gOtherPeer[96] = "";				// ... off: the --ir-peer newton was started with, or nobody
static bool	gHaveOtherPeer = false;
static long	gSerialPort = kHostSerialPort;		// docking over the network: the port (--serial-port; 0 any)


void
HostSettingsSetBeamPeers(const char* lan, const char* other)
{
	if (lan != nil)
		snprintf(gLanPeer, sizeof(gLanPeer), "%s", lan);
	gHaveOtherPeer = other != nil;
	snprintf(gOtherPeer, sizeof(gOtherPeer), "%s", other != nil ? other : "");
}


void
HostSettingsSetSerialPort(long port)
{
	// (--serial-port none: the port is still offered, on 3679, off)
	gSerialPort = port >= 0 ? port : kHostSerialPort;
}

// The settings that take effect only when newton next starts (the screen's
// size: AppLoad fixes the framebuffer's size once it is asked for) are kept
// in a file beside the store, "<store>.host" - lines of NAME=NUMBER - read
// before the display is made, when the Newton's own store is not open yet.
static char	gStartupFile[600] = "";


void
HostSettingsSetFile(const char* storePath)
{
	if (storePath != nil)
		snprintf(gStartupFile, sizeof(gStartupFile), "%s.host", storePath);
	else
		gStartupFile[0] = 0;
}


// the file's value for name, or -1
static long
StartupValue(const char* name)
{
	if (gStartupFile[0] == 0)
		return -1;
	FILE* f = fopen(gStartupFile, "r");
	if (f == nil)
		return -1;
	long value = -1;
	char line[128];
	size_t n = strlen(name);
	while (fgets(line, sizeof(line), f) != nil)
		if (strncmp(line, name, n) == 0 && line[n] == '=')
			value = strtol(line + n + 1, nil, 10);
	fclose(f);
	return value;
}


// the file's value for name set (the others kept)
static bool
SetStartupValue(const char* name, long value)
{
	if (gStartupFile[0] == 0)
		return false;
	char kept[2048] = "";
	size_t used = 0;
	size_t n = strlen(name);
	FILE* f = fopen(gStartupFile, "r");
	if (f != nil)
	{
		char line[128];
		while (fgets(line, sizeof(line), f) != nil)
			if (!(strncmp(line, name, n) == 0 && line[n] == '=') && used + strlen(line) < sizeof(kept))
			{
				strcpy(kept + used, line);
				used += strlen(line);
			}
		fclose(f);
	}
	f = fopen(gStartupFile, "w");
	if (f == nil)
		return false;
	fputs(kept, f);
	fprintf(f, "%s=%ld\n", name, value);
	fclose(f);
	return true;
}


// the panel could not be driven by newton itself (a system whose library is
// another): AppLoad's way from the next start on
void
HostSettingsDirectScreenFailed(void)
{
	SetStartupValue("directScreen", 0);
}


// whether the host's screen starts at the MessagePad's 320 x 480 unless a
// size is chosen, and so offers that among the sizes (Android's window)
static bool
MessagePadScreenOffered(void)
{
	long offered;
	return HostWindowOption("messagePadScreen", &offered) && offered != 0;
}


// the steps of the screen's scale the host can show: 1 whole (a reMarkable),
// 2 halves (Android's window); the scale chosen is kept in those steps, under
// a name of its own for each, so that 2 in halves is never read as 2x
static long
ScaleUnit(void)
{
	long unit;
	return HostWindowOption("scaleUnit", &unit) && unit >= 1 && unit <= 2 ? unit : 1;
}

static const char*
ScaleKey(long unit)
{
	return unit == 2 ? "screenHalves" : "screenScale";
}


void
HostSettingsReadStartup(void)
{
	long panel;
	if (!HostWindowOption("panelWidth", &panel))
		return;							// (a window with no screen size to choose)
	long unit = ScaleUnit();
	long scale = StartupValue(ScaleKey(unit));
	if (scale >= unit && scale <= 4 * unit)
	{
		HostWindowSetOption("startScale", scale);
		fprintf(stderr, "[host] the screen at %ld%sx (the Screen panel's size, %s)\n", scale / unit,
				scale % unit != 0 ? ".5" : "", gStartupFile);
	}
}


bool
HostSettingsColourAtStart(void)
{
	return StartupValue("colourScreen") == 1;
}


/*------------------------------------------------------------------------------
	The settings
------------------------------------------------------------------------------*/

enum Kind { kCheck, kButton, kChoice };

static Ref
Item(const char* setting, const char* label, Kind kind, long value, bool nextStart = false)
{
	RefVar item(AllocateFrame());
	SetFrameSlot(item, RefVar(Intern((char*) "setting")), RefVar(Intern((char*) setting)));
	SetFrameSlot(item, RefVar(Intern((char*) "label")), RefVar(MakeString(label)));
	SetFrameSlot(item, RefVar(Intern((char*) "kind")), RefVar(Intern((char*) (kind == kButton ? "button" : kind == kChoice ? "choice" : "check"))));
	SetFrameSlot(item, RefVar(Intern((char*) "value")), kind == kChoice ? RefVar(MAKEINT(value)) : RefVar(MAKEBOOLEAN(value != 0)));
	if (nextStart)
		SetFrameSlot(item, RefVar(Intern((char*) "nextStart")), RefVar(TRUEREF));
	return item;
}

static void
Choices(RefArg item, const char* const* choices, int count)
{
	RefVar list(MakeArray(count));
	for (int i = 0; i < count; i++)
		SetArraySlot(list, i, RefVar(MakeString(choices[i])));
	SetFrameSlot(item, RefVar(Intern((char*) "choices")), list);
}


// an e-paper panel's clean-ups: after so many quick updates, and after the
// screen has been still so long (ms) - 0 never
const int		kCleanChoices = 5;
const long					kFrontlightChoices = 4;
static const long			kFrontlights[kFrontlightChoices] = { 0, 10, 40, 100 };
static const char* const	kFrontlightNames[kFrontlightChoices] = { "Off", "Low", "Medium", "High" };
static const long			kCleanCounts[kCleanChoices] = { 10, 20, 30, 50, 0 };
static const char* const	kCleanCountNames[kCleanChoices] = { "After 10 updates", "After 20 updates", "After 30 updates", "After 50 updates", "Never" };
static const long			kCleanAfters[kCleanChoices] = { 5000, 10000, 30000, 60000, 0 };
static const char* const	kCleanAfterNames[kCleanChoices] = { "After 5 seconds", "After 10 seconds", "After 30 seconds", "After a minute", "Never" };
// a reMarkable's, with the ink in the pen's waveform (remarkable/GhostCleaner.h)
// a panel of newton's own: how long the pen rests before the writing is tidied
const int					kInkRestChoices = 4;
static const long			kInkRests[kInkRestChoices] = { 500, 1000, 1500, 2500 };
static const char* const	kInkRestNames[kInkRestChoices] = { "After half a second", "After 1 second", "After 1.5 seconds", "After 2.5 seconds" };
static const long			kPenCleanAfters[kCleanChoices] = { 2000, 5000, 10000, 30000, 0 };
static const char* const	kPenCleanAfterNames[kCleanChoices] = { "After 2 seconds", "After 5 seconds", "After 10 seconds", "After 30 seconds", "Never" };
// ... and only once the quick updates have redrawn so much of the screen
// (percent) between them - 0 any
static const long			kCleanAreas[kCleanChoices] = { 0, 2, 5, 10, 25 };
static const char* const	kCleanAreaNames[kCleanChoices] = { "Any change", "2% of the screen changed", "5% of the screen changed", "10% of the screen changed", "A quarter changed" };
// less than that cleaned up over the part redrawn, after so many quick
// updates - 0 never
static const long			kLocalCleans[kCleanChoices] = { 5, 10, 20, 50, 0 };
static const char* const	kLocalCleanNames[kCleanChoices] = { "After 5 updates", "After 10 updates", "After 20 updates", "After 50 updates", "Never" };

// the choice nearest value (one set otherwise - DevicePanelSet - shown as
// the nearest)
static long
ChoiceIndex(const long* values, int count, long value)
{
	int best = -1;
	for (int i = 0; i < count; i++)
		if ((values[i] == 0) == (value == 0)
		 && (best < 0 || labs(values[i] - value) < labs(values[best] - value)))
			best = i;
	return best < 0 ? 0 : best;
}


// the GPS receiver (hal/host/HostGPS.h): the port it is plugged into - none,
// serial port 2 ('mdem', a port of its own) or the external one - and its
// kind; and whether the panel has chosen yet (if not, newton plugs it in
// where it was told when it starts the serial port - HostSettingsPlugGPS)
static const char* const	kGPSPortChoices[3] = { "Not plugged in", "Serial port 2", "Serial port" };
static const ULong			kGPSPorts[3] = { 0, kHWLocBuiltInModem, kHWLocExternalSerial };
static const char* const	kGPSKindChoices[2] = { "NMEA", "DeLorme Tripmate" };
static bool					gGPSChosen = false;

static long
GPSPortChoice(void)
{
	ULong port = HostSerialChipGPS();
	return port == kHWLocBuiltInModem ? 1 : port == kHWLocExternalSerial ? 2 : 0;
}


void
HostSettingsPlugGPS(bool external)
{
	ULong port = external ? kHWLocExternalSerial : kHWLocBuiltInModem;
	if (HostGPSStarted() && !gGPSChosen && HostSerialChipGPS() == 0)
	{
		bool taken = HostSerialChipSetGPS(port) == noErr;
		fprintf(stderr, "[host] the GPS receiver on %s%s\n", port == kHWLocBuiltInModem ? "serial port 2" : "the serial port",
				taken ? "" : " - it could not be plugged in");
	}
}


// HostSettingsList(): the settings this host has, each {setting, label,
// kind, value} - kind 'check (value true or nil), 'button, or 'choice
// (value the index of one of its choices, an array of strings); nextStart
// true for one that takes effect when newton next starts
static Ref
FHostSettingsList(RefArg /*rcvr*/)
{
	RefVar list(MakeArray(0));
	long value;
	if (HostIRChipInstalled() != nil)
		AddArraySlot(list, RefVar(Item("lanBeam", "Beam over the network", kCheck, HostIRChipOnLan())));
	if (gSerialPort >= 0)
		AddArraySlot(list, RefVar(Item("docking", "Dock over the network", kCheck, HostSerialChipListening())));
	if (HostGPSStarted())
	{
		RefVar item(Item("gps", "GPS receiver on", kChoice, GPSPortChoice()));
		Choices(item, kGPSPortChoices, 3);
		AddArraySlot(list, item);
		RefVar kind(Item("gpsKind", "GPS receiver", kChoice, HostGPSGetKind() == kHostGPSTripmate ? 1 : 0));
		Choices(kind, kGPSKindChoices, 2);
		AddArraySlot(list, kind);
	}
	if (HostGPSPowerSwitchable())
		AddArraySlot(list, RefVar(Item("gpsPower", "The GPS on", kCheck, HostGPSPowered())));
	if (HostCellularPowerSwitchable())
		AddArraySlot(list, RefVar(Item("cellPower", "The 4G module on", kCheck, HostCellularPowered())));
	// (the LoRa mesh node's settings - its radio's power and preset, its
	// name - are the Mesh application's Prefs: comms/host/HostMesh.ns)
	if (HostWindowOption("directScreen", &value) && gStartupFile[0] != 0)
	{
		long chosen = StartupValue("directScreen");
		AddArraySlot(list, RefVar(Item("directScreen", "Fast screen (next start)", kCheck, chosen >= 0 ? chosen : value, true)));
	}
	if (HostWindowOption("waveform", &value))
	{
		RefVar item(Item("waveform", "Ink", kChoice, value));
		static const char* const kWaveforms[] = { "Fast", "Pen (quickest; ghosts)", "Gray (slowest; clean)",
													"Pen, then Fast", "Pen, then Gray" };
		Choices(item, kWaveforms, 5);
		AddArraySlot(list, item);
	}
	if (HostWindowOption("windows", &value))
	{
		RefVar item(Item("windows", "Windows", kChoice, value));
		static const char* const kWindows[] = { "Clean", "With a flash (no ghosts)", "Fast" };
		Choices(item, kWindows, 3);
		AddArraySlot(list, item);
	}
	if (HostWindowOption("inkRest", &value))
	{
		RefVar item(Item("inkRest", "Writing tidied", kChoice, ChoiceIndex(kInkRests, kInkRestChoices, value)));
		Choices(item, kInkRestNames, kInkRestChoices);
		AddArraySlot(list, item);
	}
	if (HostWindowOption("animations", &value))
		AddArraySlot(list, RefVar(Item("animations", "Animations", kCheck, value)));
	if (HostWindowOption("tapShown", &value))
		AddArraySlot(list, RefVar(Item("tapShown", "Buttons darken on a quick tap", kCheck, value)));
	if (HostWindowOption("directPen", &value))
		AddArraySlot(list, RefVar(Item("directPen", "Read the Marker directly", kCheck, value)));
	if (HostWindowOption("touch", &value))
		AddArraySlot(list, RefVar(Item("touch", "A finger is the pen", kCheck, value)));
	if (HostWindowOption("eraser", &value))
		AddArraySlot(list, RefVar(Item("eraser", "The pen's eraser writes too", kCheck, value)));
	if (HostWindowOption("followTilt", &value))
		AddArraySlot(list, RefVar(Item("followTilt", "Turn with the tablet", kCheck, value)));
	long scale, panelWidth, panelHeight;
	if (HostWindowOption("scale", &scale) && HostWindowOption("panelWidth", &panelWidth) && HostWindowOption("panelHeight", &panelHeight)
	 && gStartupFile[0] != 0)
	{
		// a host whose screen starts at the MessagePad's size unless one
		// is chosen (Android) offers that size first, kept as scale 0
		// (choice 0 that size, then the scales from 1x to 4x in the host's
		// steps: choice i is scale i - offered + unit, in steps)
		long unit = ScaleUnit();
		long offered = MessagePadScreenOffered() ? 1 : 0;
		long chosen = StartupValue(ScaleKey(unit));
		long index;
		if (chosen >= unit && chosen <= 4 * unit)
			index = chosen - unit + offered;
		else if (offered)
			index = 0;
		else
			index = scale - unit;
		RefVar item(Item("screenScale", "Screen (next start)", kChoice, index, true));
		char text[8][40];
		const char* choices[8];
		long n = 0;
		if (offered)
		{
			snprintf(text[n], sizeof(text[0]), "MessagePad: 320 x 480");
			choices[n] = text[n];
			n++;
		}
		for (long k = unit; k <= 4 * unit; k++, n++)
		{
			snprintf(text[n], sizeof(text[0]), "%ld%sx: %ld x %ld", k / unit, k % unit != 0 ? ".5" : "",
					 (panelWidth * unit / k) & ~1L, (panelHeight * unit / k) & ~1L);
			choices[n] = text[n];
		}
		Choices(item, choices, n);
		AddArraySlot(list, item);
	}
	long colourChosen = StartupValue("colourScreen");
	if (gStartupFile[0] != 0 && (ColourScreen() || colourChosen >= 0))
	{
		// the colour screen (qd/Colour.h): eight bits whose values a
		// palette's - the depth is fixed when the screen is made.  Behind
		// --colour: offered only once colour has been asked for (--colour,
		// or this setting already kept), so that it can be turned off again
		// here - nothing among the usual packages draws in colour
		AddArraySlot(list, RefVar(Item("colourScreen", "Colour screen (next start)", kCheck, colourChosen >= 0 ? colourChosen : ColourScreen(), true)));
	}
	if (HostFontsAvailable())
	{
		AddArraySlot(list, RefVar(Item("hostFonts", "More fonts from the host", kCheck, HostFontFamiliesAdded())));
		// (a button done in NewtonScript: HostSettings.ns's OpenFontChooser)
		RefVar chooser(Item("hostFontChooser", "Choose fonts...", kButton, 0));
		SetFrameSlot(chooser, RefVar(Intern((char*) "action")), RefVar(Intern((char*) "OpenFontChooser")));
		AddArraySlot(list, chooser);
	}
	// a frontlight (the T-Deck Max's: host/esp32/main/tdeck_board.cpp)
	if (HostWindowOption("frontlight", &value))
	{
		RefVar item(Item("frontlight", "Frontlight", kChoice, ChoiceIndex(kFrontlights, kFrontlightChoices, value)));
		Choices(item, kFrontlightNames, kFrontlightChoices);
		AddArraySlot(list, item);
	}
	// an e-paper panel's quick (partial) updates and the full ones that
	// clean up their ghosts (the T-Deck Pro's: host/esp32/main/tdeck_panel.cpp)
	if (HostWindowOption("bigChange", &value))
		AddArraySlot(list, RefVar(Item("bigChange", "A new page drawn in full", kCheck, value < 100)));
	if (HostWindowOption("cleanCount", &value))
	{
		RefVar item(Item("cleanCount", "Clean up", kChoice, ChoiceIndex(kCleanCounts, kCleanChoices, value)));
		Choices(item, kCleanCountNames, kCleanChoices);
		AddArraySlot(list, item);
	}
	if (HostWindowOption("cleanAfter", &value))
	{
		RefVar item(Item("cleanAfter", "... and when still", kChoice, ChoiceIndex(kCleanAfters, kCleanChoices, value)));
		Choices(item, kCleanAfterNames, kCleanChoices);
		AddArraySlot(list, item);
	}
	if (HostWindowOption("cleanArea", &value))
	{
		RefVar item(Item("cleanArea", "... once", kChoice, ChoiceIndex(kCleanAreas, kCleanChoices, value)));
		Choices(item, kCleanAreaNames, kCleanChoices);
		AddArraySlot(list, item);
	}
	if (HostWindowOption("localClean", &value))
	{
		RefVar item(Item("localClean", "Small changes cleaned up", kChoice, ChoiceIndex(kLocalCleans, kCleanChoices, value)));
		Choices(item, kLocalCleanNames, kCleanChoices);
		AddArraySlot(list, item);
	}
	if (HostWindowOption("penCleanAfter", &value))
	{
		RefVar item(Item("penCleanAfter", "Pen ink: clean up", kChoice, ChoiceIndex(kPenCleanAfters, kCleanChoices, value)));
		Choices(item, kPenCleanAfterNames, kCleanChoices);
		AddArraySlot(list, item);
	}
	if (HostWindowOption("clearGhosts", &value))
		AddArraySlot(list, RefVar(Item("clearGhosts", "Clear ghosts", kButton, 0)));
	// (a button done in NewtonScript: HostSettings.ns's ShutDown)
	if (HostQuickSheetCanPowerOff())
	{
		RefVar shutDown(Item("shutDown", "Shut down", kButton, 0));
		SetFrameSlot(shutDown, RefVar(Intern((char*) "action")), RefVar(Intern((char*) "ShutDown")));
		AddArraySlot(list, shutDown);
	}
	return list;
}


// HostSetSetting(setting, value): the host told; ==> whether it took it
static Ref
FHostSetSetting(RefArg /*rcvr*/, RefArg setting, RefArg value)
{
	if (!IsSymbol(setting))
		return NILREF;
	const char* name = SymbolName(setting);
	bool on = NOTNIL(value);
	if (strcmp(name, "lanBeam") == 0)
	{
		if (HostIRChipInstalled() == nil)
			return NILREF;
		if (on == (HostIRChipOnLan() != 0))
			return TRUEREF;
		NewtonErr err = HostIRChipSetPeer(on ? gLanPeer : (gHaveOtherPeer ? gOtherPeer : nil));
		fprintf(stderr, "[host] beaming over the network %s%s\n", on ? "on" : "off", err != noErr ? " - the medium could not be opened" : "");
		return MAKEBOOLEAN(err == noErr);
	}
	if (strcmp(name, "docking") == 0)
	{
		if (gSerialPort < 0)
			return NILREF;
		bool taken = HostSerialChipSetListening(on, (unsigned short) gSerialPort) == noErr;
		if (taken && on)
			fprintf(stderr, "[host] docking over the network on: serial port %u\n", (unsigned) HostSerialChipPort());
		else
			fprintf(stderr, "[host] docking over the network %s%s\n", on ? "on" : "off", taken ? "" : " - the port could not be opened");
		return MAKEBOOLEAN(taken);
	}
	if (strcmp(name, "gps") == 0)
	{
		if (!HostGPSStarted() || !ISINT(value) || RINT(value) < 0 || RINT(value) > 2)
			return NILREF;
		gGPSChosen = true;
		bool taken = HostSerialChipSetGPS(kGPSPorts[RINT(value)]) == noErr;
		fprintf(stderr, "[host] GPS receiver on: %s%s\n", kGPSPortChoices[RINT(value)], taken ? "" : " - not taken");
		return MAKEBOOLEAN(taken);
	}
	if (strcmp(name, "gpsKind") == 0)
	{
		if (!HostGPSStarted() || !ISINT(value) || RINT(value) < 0 || RINT(value) > 1)
			return NILREF;
		HostGPSSetKind(RINT(value) == 1 ? kHostGPSTripmate : kHostGPSNMEA);
		fprintf(stderr, "[host] GPS receiver: %s\n", kGPSKindChoices[RINT(value)]);
		return TRUEREF;
	}
	if (strcmp(name, "gpsPower") == 0)
	{
		if (!HostGPSPowerSwitchable())
			return NILREF;
		bool taken = HostGPSSetPower(on);
		fprintf(stderr, "[host] the GPS %s%s\n", on ? "on" : "off", taken ? "" : " - it could not be switched");
		return MAKEBOOLEAN(taken);
	}
	if (strcmp(name, "cellPower") == 0)
	{
		if (!HostCellularPowerSwitchable())
			return NILREF;
		bool taken = HostCellularSetPower(on);
		fprintf(stderr, "[host] the 4G module %s%s\n", on ? "on" : "off", taken ? "" : " - it could not be switched");
		return MAKEBOOLEAN(taken);
	}
	if (strcmp(name, "waveform") == 0 || strcmp(name, "windows") == 0)
		return MAKEBOOLEAN(ISINT(value) && HostWindowSetOption(name, RINT(value)));
	if (strcmp(name, "screenScale") == 0)
	{
		long scale;
		long unit = ScaleUnit();
		long offered = MessagePadScreenOffered() ? 1 : 0;
		if (!ISINT(value) || RINT(value) < 0 || RINT(value) > 3 * unit + offered || !HostWindowOption("scale", &scale))
			return NILREF;
		long chosen = (offered && RINT(value) == 0) ? 0 : RINT(value) - offered + unit;
		bool taken = SetStartupValue(ScaleKey(unit), chosen);
		if (chosen == 0)
			fprintf(stderr, "[host] the screen the MessagePad's when newton next starts%s\n", taken ? "" : " - not kept");
		else
			fprintf(stderr, "[host] the screen at %ld%sx when newton next starts%s\n", chosen / unit,
					chosen % unit != 0 ? ".5" : "", taken ? "" : " - not kept");
		return MAKEBOOLEAN(taken);
	}
	if (strcmp(name, "directScreen") == 0)
	{
		bool taken = SetStartupValue(name, on ? 1 : 0);
		fprintf(stderr, "[host] the panel %s when newton next starts%s\n", on ? "newton's own" : "AppLoad's", taken ? "" : " - not kept");
		return MAKEBOOLEAN(taken);
	}
	if (strcmp(name, "colourScreen") == 0)
	{
		bool taken = SetStartupValue("colourScreen", on ? 1 : 0);
		fprintf(stderr, "[host] the colour screen %s when newton next starts%s\n", on ? "on" : "off", taken ? "" : " - not kept");
		return MAKEBOOLEAN(taken);
	}
	if (strcmp(name, "hostFonts") == 0)
	{
		// the host's families in vars.fonts, so that every font menu offers
		// them (qd/HostFonts.h) - or taken out again, text in them then
		// drawn in the user's font
		if (!HostFontsAvailable())
			return NILREF;
		if (on && !HostFontFamiliesAdded())
		{
			long added = AddHostFontFamilies(HostFontsChosen());
			fprintf(stderr, "[host] %ld of the host's font families added\n", added);
		}
		else if (!on && HostFontFamiliesAdded())
		{
			RemoveHostFontFamilies();
			fprintf(stderr, "[host] the host's font families taken out\n");
		}
		return TRUEREF;
	}
	if (strcmp(name, "frontlight") == 0)
	{
		if (!ISINT(value) || RINT(value) < 0 || RINT(value) >= kFrontlightChoices)
			return NILREF;
		return MAKEBOOLEAN(HostWindowSetOption(name, kFrontlights[RINT(value)]));
	}
	if (strcmp(name, "inkRest") == 0)
	{
		if (!ISINT(value) || RINT(value) < 0 || RINT(value) >= kInkRestChoices)
			return NILREF;
		return MAKEBOOLEAN(HostWindowSetOption(name, kInkRests[RINT(value)]));
	}
	if (strcmp(name, "bigChange") == 0)
		return MAKEBOOLEAN(HostWindowSetOption(name, on ? 12 : 100));
	if (strcmp(name, "cleanCount") == 0 || strcmp(name, "cleanAfter") == 0 || strcmp(name, "cleanArea") == 0
	 || strcmp(name, "localClean") == 0 || strcmp(name, "penCleanAfter") == 0)
	{
		const long* values = strcmp(name, "cleanCount") == 0 ? kCleanCounts : strcmp(name, "cleanAfter") == 0 ? kCleanAfters
						   : strcmp(name, "cleanArea") == 0 ? kCleanAreas
						   : strcmp(name, "penCleanAfter") == 0 ? kPenCleanAfters : kLocalCleans;
		if (!ISINT(value) || RINT(value) < 0 || RINT(value) >= kCleanChoices)
			return NILREF;
		return MAKEBOOLEAN(HostWindowSetOption(name, values[RINT(value)]));
	}
	if (strcmp(name, "animations") == 0)
	{
		if (!HostWindowSetOption(name, on ? 1 : 0))
			return NILREF;
		long fast;
		gHostNoViewEffects = !on && HostWindowOption("fastScreen", &fast) && fast != 0;	// (views/Animate.h)
		return TRUEREF;
	}
	if (strcmp(name, "tapShown") == 0 || strcmp(name, "directPen") == 0 || strcmp(name, "touch") == 0 || strcmp(name, "eraser") == 0 || strcmp(name, "followTilt") == 0 || strcmp(name, "clearGhosts") == 0)
	{
		bool taken = HostWindowSetOption(name, on ? 1 : 0);
		if (taken && strcmp(name, "clearGhosts") != 0)
			fprintf(stderr, "[host] %s %s\n", name, on ? "on" : "off");
		return MAKEBOOLEAN(taken);
	}
	return NILREF;
}


/*------------------------------------------------------------------------------
	The pen's calibration at a new screen size

	The tablet's calibration kept in the System soup (its "Calibration"
	entry) maps the panel's raw readings to pixels of the display it was
	made on; the host's panel reads eight, four, two or one to the pixel by
	the display's longer side (hal/host/HostTabletDriver.cpp), so at another
	size it is out by a factor of two or more.  When the longer side is not
	the one newton last started with (the Host panel's Screen size, kept
	beside the store), the entry is given the factory calibration for this
	size - which the driver still holds before the kept one is read back,
	and which is exact in every orientation - just before it is read back
	(gNewtHostBeforeCalibration).
------------------------------------------------------------------------------*/

// the display's longer side to keep once the calibration has been dealt
// with (0: nothing waiting), and whether the reset has run
static long	gPendingSide = 0;
static bool	gResetRan = false;

static Ref
Sym(const char* name)
{
	return Intern((char*) name);
}

// (made of calls rather than compiled NewtonScript: this runs inside the
// newt world's MainConstructor, before the compiler can be used - a
// compiled block failed there with evt.ex.fr.comp; the calls are what the
// ROM's loadcalibration block itself makes just after)
static void
ResetCalibration(void)
{
	gResetRan = true;
	newton_try
	{
		RefVar stores(NSCallGlobalFn(RefVar(Sym("GetStores"))));
		RefVar soup;
		if (IsArray(stores) && Length(stores) > 0)
			soup = NSSend(RefVar(GetArraySlot(stores, 0)), RefVar(Sym("GetSoup")), RefVar(MakeString("System")));
		RefVar entry;
		if (NOTNIL(soup))
		{
			RefVar spec(AllocateFrame());
			SetFrameSlot(spec, RefVar(Sym("type")), RefVar(Sym("index")));
			SetFrameSlot(spec, RefVar(Sym("indexPath")), RefVar(Sym("tag")));
			SetFrameSlot(spec, RefVar(Sym("beginKey")), RefVar(MakeString("Calibration")));
			SetFrameSlot(spec, RefVar(Sym("endKey")), RefVar(MakeString("Calibration")));
			RefVar cursor(NSSend(soup, RefVar(Sym("Query")), spec));
			if (NOTNIL(cursor))
				entry = NSSend(cursor, RefVar(Sym("Entry")));
		}
		if (IsFrame(entry))
		{
			// the driver still holds the factory calibration for this size
			RefVar factory(NSCallGlobalFn(RefVar(Sym("GetCalibration"))));
			SetFrameSlot(entry, RefVar(Sym("data")), factory);
			RefVar rotated(MakeArray(4));
			for (int i = 0; i < 4; i++)
				SetArraySlot(rotated, i, RefVar(Clone(factory)));
			SetFrameSlot(entry, RefVar(Sym("rotated")), rotated);
			NSCallGlobalFn(RefVar(Sym("EntryChange")), entry);
			fprintf(stderr, "[host] the pen's calibration reset to the factory one for the new screen size\n");
		}
		else
			fprintf(stderr, "[host] the pen's calibration not kept yet: nothing to reset for the new screen size\n");
		// (kept only now: a reset that failed is tried again at the next start)
		SetStartupValue("displaySide", gPendingSide);
		gPendingSide = 0;
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] the pen's calibration could not be reset: %s\n", CurrentException()->name);
	}
	end_try;
}


void
HostSettingsNoteDisplay(long width, long height)
{
	// (on every host, windowed or not: the host's panel reads more raw
	//  steps a pixel on a smaller screen, HostTabletDriver.cpp, so a store
	//  calibrated at one size put every tap wrong at another - it was done
	//  only on the reMarkable, whose screen size is chosen in the panel)
	long longer = width > height ? width : height;
	long was = StartupValue("displaySide");
	if (was > 0 && was != longer)
	{
		gNewtHostBeforeCalibration = ResetCalibration;	// (it keeps the new side when it has done its work)
		gPendingSide = longer;
	}
	else if (was != longer)
		SetStartupValue("displaySide", longer);
}


void
HostInstallSettings(void)
{
	// (a store whose Setup has still to run is calibrated afresh at this size
	// by Setup itself: the reset did not run, and the size is kept now)
	if (gPendingSide != 0 && !gResetRan)
	{
		SetStartupValue("displaySide", gPendingSide);
		gPendingSide = 0;
	}
	RefVar functions(gFunctionFrame);
	SetFrameSlot(functions, RefVar(Intern((char*) "HostSettingsList")), RefVar(MakeCFunction((void*) FHostSettingsList, 0, nil)));
	SetFrameSlot(functions, RefVar(Intern((char*) "HostSetSetting")), RefVar(MakeCFunction((void*) FHostSetSetting, 2, nil)));
	newton_try
	{
		RefVar fn(ParseString(RefVar(MakeString(gHostSettingsSource))));
		RefVar settings(InterpretBlock(fn, RefVar()));
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "HostSettings:host")), settings);
		NSSend(settings, RefVar(Intern((char*) "Start")));
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] the Host preferences panel did not start: %s\n", CurrentException()->name);
	}
	end_try;
}
