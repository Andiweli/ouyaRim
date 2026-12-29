/* The settings the game does not have, in the other languages Skyrim is sold in (English and German: ui_say_de.inc.h). Everything
 * else of our own stays English there. */
enum { SAY_FR, SAY_IT, SAY_ES, SAY_PL, SAY_CS, SAY_RU, SAY_ZH, SAY_JA, SAY_LANGS };
static const char *const k_say_yes[SAY_LANGS] = {"Oui", "S\xC3\xAC", "S\xC3\xAD", "Tak", "Ano", "Да", "是", "はい"}; /* the game's sYesText */
static const struct { const char *en, *in[SAY_LANGS]; } k_say_lang[] = {
    {"Performance", {"Performances", "Prestazioni", "Rendimiento", "Wydajność", "Výkon", "Производительность", "效能", "パフォーマンス"}},
    {"Character Shadows", {"Ombres des personnages", "Ombre dei personaggi", "Sombras de personajes", "Cienie postaci", "Stíny postav", "Тени персонажей", "人物陰影", "人物の影"}},
    {"Object Shadows", {"Ombres des objets", "Ombre degli oggetti", "Sombras de objetos", "Cienie obiektów", "Stíny objektů", "Тени объектов", "物體陰影", "物の影"}},
    {"Far View", {"Vue à grande distance", "Distanza visiva alta", "Gran distancia visual", "Duży zasięg widzenia", "Velký dohled", "Дальний обзор", "遠距離視野", "遠くまで表示"}},
    {"Clouds and Fog", {"Nuages et brouillard", "Nuvole e nebbia", "Nubes y niebla", "Chmury i mgła", "Mraky a mlha", "Облака и туман", "雲與霧", "雲と霧"}},
    {"Particles", {"Particules", "Particelle", "Partículas", "Cząsteczki", "Částice", "Частицы", "粒子效果", "パーティクル"}},
    {"FPS Counter", {"Compteur FPS", "Contatore FPS", "Contador de FPS", "Licznik FPS", "Počítadlo FPS", "Счётчик FPS", "FPS顯示", "FPS表示"}},
    {"Field of View", {"Champ de vision", "Campo visivo", "Campo de visión", "Pole widzenia", "Zorné pole", "Поле зрения", "視角", "視野角"}},
    {"HUD Size", {"Taille du HUD", "Dimensioni HUD", "Tamaño del HUD", "Rozmiar HUD", "Velikost HUD", "Размер HUD", "HUD大小", "HUDの大きさ"}},
    {"Subtitle Size", {"Taille des sous-titres", "Dimensioni sottotitoli", "Tamaño de subtítulos", "Rozmiar napisów", "Velikost titulků", "Размер субтитров", "字幕大小", "字幕の大きさ"}},
    {"Dialogue Text Size", {"Taille des dialogues", "Dimensioni dialoghi", "Tamaño de diálogos", "Rozmiar dialogów", "Velikost dialogů", "Размер диалогов", "對話文字大小", "会話の文字の大きさ"}},
    {"Move", {"Se déplacer", "Muoviti", "Moverse", "Ruch", "Pohyb", "Движение", "移動", "移動"}},
    {"Look", {"Regarder", "Guarda", "Mirar", "Rozglądanie", "Rozhlížení", "Обзор", "視角移動", "視点"}},
};
