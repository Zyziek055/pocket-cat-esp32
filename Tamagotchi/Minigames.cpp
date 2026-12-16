#include "Minigame.h"
#include "CatchGame.h"
#include "MouseHuntGame.h"
#include "EchoGame.h"

// Game list order. To add a game: write a final Minigame subclass with one
// static instance, list it here and raise MINIGAME_COUNT in Minigame.h.
Minigame* const MINIGAMES[MINIGAME_COUNT] = {&catchGame, &mouseHuntGame, &echoGame};
