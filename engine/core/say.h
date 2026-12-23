/* The game's own words for what the engine says, in the data's language. The ui knows them (ui_say) and sets `osk_say`; without a ui
 * (tests, tools) the English comes back as it is. For the parts below the ui: quests, items. */
#pragma once
extern const char *(*osk_say)(const char *en);
