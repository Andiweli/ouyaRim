/* The settings the game does not have, in the other languages Skyrim is sold in (English and German: ui_say_de.inc.h). Everything
 * else of our own stays English there. */
enum { SAY_FR, SAY_IT, SAY_ES, SAY_PL, SAY_CS, SAY_RU, SAY_ZH, SAY_JA, SAY_LANGS };
static const char *const k_say_yes[SAY_LANGS] = {"Oui", "S\xC3\xAC", "S\xC3\xAD", "Tak", "Ano", "Да", "是", "はい"}; /* the game's sYesText */
static const struct { const char *en, *in[SAY_LANGS]; } k_say_lang[] = {
    {"Performance", {"Performances", "Prestazioni", "Rendimiento", "Wydajność", "Výkon", "Производительность", "效能", "パフォーマンス"}},
    {"Character Shadows", {"Ombres des personnages", "Ombre dei personaggi", "Sombras de personajes", "Cienie postaci", "Stíny postav", "Тени персонажей", "人物陰影", "人物の影"}},
    {"Object Shadows", {"Ombres des objets", "Ombre degli oggetti", "Sombras de objetos", "Cienie obiektów", "Stíny objektů", "Тени объектов", "物體陰影", "物の影"}},
    {"Far View", {"Vue à grande distance", "Distanza visiva alta", "Gran distancia visual", "Duży zasięg widzenia", "Velký dohled", "Дальний обзор", "遠距離視野", "遠くまで表示"}},
    {"Clouds", {"Nuages", "Nuvole", "Nubes", "Chmury", "Mraky", "Облака", "雲", "雲"}},
    {"Clouds and Fog", {"Nuages et brouillard", "Nuvole e nebbia", "Nubes y niebla", "Chmury i mgła", "Mraky a mlha", "Облака и туман", "雲與霧", "雲と霧"}},
    {"Particles", {"Particules", "Particelle", "Partículas", "Cząsteczki", "Částice", "Частицы", "粒子效果", "パーティクル"}},
    {"Shadows", {"Ombres", "Ombre", "Sombras", "Cienie", "Stíny", "Тени", "陰影", "影"}},
    {"FPS Counter", {"Compteur FPS", "Contatore FPS", "Contador de FPS", "Licznik FPS", "Počítadlo FPS", "Счётчик FPS", "FPS顯示", "FPS表示"}},
    {"Swap Audio L/R", {"Inverser audio G/D", "Inverti audio S/D", "Invertir audio I/D", "Zamień audio L/P", "Prohodit zvuk L/P", "Поменять звук Л/П", "聲道互換 左/右", "音声の左右入替"}},
    {"Anti-Aliasing", {"Anticrénelage", "Antialiasing", "Antialiasing", "Wygładzanie krawędzi", "Vyhlazování hran", "Сглаживание", "反鋸齒", "アンチエイリアス"}},
    {"Off", {"Non", "No", "No", "Wył.", "Vypnuto", "Выкл.", "關", "オフ"}},
    {"Start the game again for this change.", {"Redémarrez le jeu pour appliquer ce changement.", "Riavvia il gioco per applicare la modifica.", "Reinicia el juego para aplicar el cambio.", "Zmiana zadziała po ponownym uruchomieniu gry.", "Změna se projeví po restartu hry.", "Изменение вступит в силу после перезапуска игры.", "重新啟動遊戲後生效。", "変更はゲームの再起動後に有効になります。"}},
    {"Field of View", {"Champ de vision", "Campo visivo", "Campo de visión", "Pole widzenia", "Zorné pole", "Поле зрения", "視角", "視野角"}},
    {"HUD Size", {"Taille du HUD", "Dimensioni HUD", "Tamaño del HUD", "Rozmiar HUD", "Velikost HUD", "Размер HUD", "HUD大小", "HUDの大きさ"}},
    {"Subtitle Size", {"Taille des sous-titres", "Dimensioni sottotitoli", "Tamaño de subtítulos", "Rozmiar napisów", "Velikost titulků", "Размер субтитров", "字幕大小", "字幕の大きさ"}},
    {"Dialogue Text Size", {"Taille des dialogues", "Dimensioni dialoghi", "Tamaño de diálogos", "Rozmiar dialogów", "Velikost dialogů", "Размер диалогов", "對話文字大小", "会話の文字の大きさ"}},
    {"Move", {"Se déplacer", "Muoviti", "Moverse", "Ruch", "Pohyb", "Движение", "移動", "移動"}},
    {"Look", {"Regarder", "Guarda", "Mirar", "Rozglądanie", "Rozhlížení", "Обзор", "視角移動", "視点"}},
    {"Wait/Rest", {"Attendre", "Attendi", "Esperar", "Czekaj", "Čekat", "Ждать", "等待", "待機"}},
};
