/* Forced in with -include for the trace build: a deterministic virtual clock, so
   every frame wait completes at once while the game's timing logic is unchanged. */
#define SDL_GetTicks trace_GetTicks
#define SDL_Delay trace_Delay
#define SDL_PollEvent trace_PollEvent   /* TYR_KEYS */
