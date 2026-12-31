// How a suspect who got away is dressed, for the calls where the officer has to find them: outfits of the suspects' models,
// photographed in the game with tools/looks and put into words. Included once, inside the plugin's namespace.

struct Known { int model; uint32_t outfit; bool male; const char* words; };  // MODEL is the place in kSuspects
const Known kKnown[] = {
    {0, 0xDC7E739Bu, true, "yellow polo shirt, beige shorts"},
    {0, 0x4D85D5C8u, true, "black T-shirt, green shorts, dark cap"},
    {0, 0xEA5E0F7Au, true, "purple T-shirt, blue jeans, light cap"},
    {1, 0xDC7E739Bu, false, "red T-shirt, dark shorts"},
    {1, 0xCE8DD7BAu, false, "pink sleeveless top, dark shorts"},
    {1, 0xEA5E0F7Au, false, "green long-sleeved top, beige pants"},
    {2, 0xDC7E739Bu, true, "purple shirt, white pants"},
    {2, 0x5B7D71B7u, true, "dark red shirt, brown pants"},
    {2, 0xEA5E0F7Au, true, "yellow long-sleeved shirt, light jeans"},
    {3, 0xDC7E739Bu, false, "pink sleeveless top, bright green pants"},
    {3, 0x5B7D71B7u, false, "blue top, white pants"},
    {3, 0x4D85D5C8u, false, "yellow top, yellow patterned pants"},
    {4, 0x3F4D392Bu, true, "white sleeveless shirt, bright pink shorts"},
    {4, 0x5B7D71B7u, true, "white T-shirt, yellow shorts, pink cap"},
    {4, 0xEA5E0F7Au, true, "red T-shirt, dark shorts, gray cap"},
    {5, 0xDC7E739Bu, false, "orange top, turquoise leggings"},
    {5, 0xAB2E90FCu, false, "pink top, pink cap, colorful shorts"},
    {5, 0xEA5E0F7Au, false, "white long-sleeved top, orange leggings"},
    {6, 0x67FB0A96u, true, "orange shirt, beige shorts"},
    {6, 0x5B7D71B7u, true, "dark red polo shirt, white pants"},
};
bool looksKnown() { return g_outfitCalls.list && g_outfitCalls.request; }
// Puts one of them on somebody. Waits.
bool wearKnown(Ped p, const Known& k) {
    OutfitRequest q;
    if (!looksKnown() || !requestOutfit(kSuspects[k.model], k.outfit, &q)) return false;
    for (const double until = g_clock + 5; !outfitLoaded(q) && g_clock < until && exists(p);) WAIT(0);
    const bool on = exists(p) && outfitLoaded(q) && wearOutfit(p, q);
    dropOutfit(q);
    return on;
}

// Two people and two versions of what happened. The one who started it and the one who was hit tell it differently.
struct Story { const char* starter; const char* victim; };
const Story kStories[] = {
    {"Says the other one owes money and \"had it coming\"", "Says they were asked for money, then hit twice"},
    {"Says it's about a parking spot. Leaves out who hit first", "Says they parked, got shouted at, then punched"},
    {"Says nothing happened, then calls it self-defense", "Says they were followed here and grabbed"},
    {"Says the other one swung first. Can't say with which hand", "Says a right-hand punch came out of nowhere"},
    {"Says they \"only pushed back\" and wants to leave", "Says they were shoved into a wall over nothing"},
};
const char* const kStarterMarks[] = {"Red, swollen knuckles on the right hand", "Fresh scrapes across the knuckles", "Knuckles are red, face has no marks"};
const char* const kVictimMarks[] = {"A split lip, still bleeding", "A bruise coming up under one eye", "Scratches on the forearms, hands are clean"};
const char* const kNoMarks[] = {"No marks that say much", "A torn sleeve, nothing else"};
