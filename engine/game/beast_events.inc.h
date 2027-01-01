/* What the clips of a beast form say (beast.c, vlord.c). */
enum { K_SOUND = 1, K_FOOT, K_SWING, K_HIT, K_BITE, K_NEXT_L, K_NEXT_R, K_STOP, K_MOVE };
typedef struct ClipEvent { u8 clip, kind; f32 t; const char *name; } ClipEvent;
