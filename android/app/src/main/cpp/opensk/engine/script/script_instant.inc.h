/* The natives the original runs at once (TESV.exe: the ones its registration marks as callable from the script threads). Every
 * other native waits for the game's own thread: the script goes on in the next frame. One class a line, in lower case. */
static const char *const k_instant[] = {
    "activemagiceffect addinventoryeventfilter removeallinventoryeventfilters removeinventoryeventfilter startobjectprofiling stopobjectprofiling ",
    "alias getowningquest registerforanimationevent registerforlos registerforsinglelosgain registerforsingleloslost registerforsingleupdate registerforsingleupdategametime registerforsleep registerfortrackedstatsevent registerforupdate registerforupdategametime startobjectprofiling stopobjectprofiling unregisterforanimationevent unregisterforlos unregisterforsleep unregisterfortrackedstatsevent unregisterforupdate unregisterforupdategametime ",
    "debug closeuserlog dumpaliasdata openuserlog startscriptprofiling startstackprofiling stopscriptprofiling stopstackprofiling trace tracestack traceuser ",
    "form startobjectprofiling stopobjectprofiling ",
    "game getform getformfromfile ",
    "globalvariable getvalue setvalue ",
    "locationalias clear forcelocationto getlocation ",
    "math ceiling degreestoradians floor radianstodegrees abs acos asin atan cos pow sin sqrt tan ",
    "objectreference addinventoryeventfilter additem disable disablenowait enable enablenowait removeallinventoryeventfilters removeinventoryeventfilter ",
    "referencealias addinventoryeventfilter clear forcerefto getreference removeallinventoryeventfilters removeinventoryeventfilter ",
    "scroll cast ",
    "spell cast remotecast ",
};
