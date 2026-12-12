/*
	File:		host/android/HostAndroid.h

	Contains:	What android/AndroidMain.cpp (the activity's event thread) and
				android/HostWindow.cpp (the display and the pen) say to each
				other.  Not part of host/HostWindow.h: only the Android build
				has an activity.
*/

#ifndef __HOSTANDROID_H
#define __HOSTANDROID_H

struct ANativeWindow;
struct AInputEvent;
#include <jni.h>

// android_main has run: the process is the activity's, so there can be a window
void	HostAndroidSetActive(bool active);
bool	HostAndroidActive(void);

// the activity's window came (or, nil, went)
void	HostAndroidSetWindow(ANativeWindow* window);
// a motion event of the activity ==> 1 when taken
int		HostAndroidInput(AInputEvent* event);
// the activity is being destroyed: the run ends
void	HostAndroidDestroyed(void);

// the activity's Java side (the Viwoods fast ink): its VM and the activity, from android_main's thread
void	HostAndroidSetActivity(JavaVM* vm, JNIEnv* env, jobject activity);
void	HostAndroidJava(JavaVM** vm, jobject* activity);	// ... and back (a global reference; nil before)
// how many of the tablet's pixels a display pixel takes, and the display's size in them
float	HostAndroidDisplayScale(long* width, long* height);
// the activity went to the background (true) or came back
void	HostAndroidPaused(bool paused);

// the microphone (HostAudio.cpp): whether the tablet has one, whether the user lets newton
// record (the RECORD_AUDIO permission), and the system's question put to the user
bool	HostAndroidHasMicrophone(void);
bool	HostAndroidMayRecord(void);
void	HostAndroidAskToRecord(void);

// the tablet's battery, as the system tells it: given to power/host/HostBattery.h as its source
struct HostBatteryReading;
bool	HostAndroidBattery(HostBatteryReading* reading);

// the display report (Diag.cpp, an APK made with build_apk.py --diag): drawn on the window, shown for 100 s
void	HostAndroidDiagnose(JavaVM* vm, ANativeWindow* window);
void	HostAndroidSetDiag(bool on);
// the Viwoods writing overlay while the pen is down (an APK made with build_apk.py --overlay)
void	HostAndroidSetOverlay(bool on);

#endif	/* __HOSTANDROID_H */
