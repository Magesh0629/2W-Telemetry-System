#pragma once
#include <Arduino.h>
namespace pts { enum class ThemeId:uint8_t{Dark,RaceRed,BmwBlue,KtmOrange,NightVision}; struct Theme {uint16_t background,panel,text,muted,accent,warning,danger,ok,grid;}; const Theme& theme(ThemeId id); }
