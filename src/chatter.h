// The other officers on duty, heard in the background: traffic stops, false alarms, a cow on the highway.
#pragma once

// While it's getting serious the channel belongs to the player's case.
bool holdTheAir() {
    if (!g_call) return false;
    switch (g_call->phase) {
    case Phase::Driving: case Phase::PullOver: case Phase::Talking: case Phase::Care: case Phase::Custody: case Phase::Loading: case Phase::Seated: case Phase::Handover: return false;
    default: return true;
    }
}
int talkCount() { return kTalk[std::size(kTalk) - 1].talk + 1; }
bool followsUp(int talk) {
    for (const TalkLine& t : kTalk) if (t.talk == talk) return t.after;
    return false;
}
void beginTalk(int talk) {
    for (const TalkLine& t : kTalk) if (t.talk == talk) g_chat.next.push_back(&t.line);
    if (g_chat.next.empty()) return;
    log(std::string("chatter: ") + g_chat.next.front()->text);
    if (talk + 1 < talkCount() && followsUp(talk + 1)) g_chat.follow = talk + 1, g_chat.followAt = g_clock + 90 + randomInt(80);
}
void nextTalk() {
    if (g_chat.follow >= 0) {
        const int talk = g_chat.follow;
        if (g_clock >= g_chat.followAt) { g_chat.follow = -1; beginTalk(talk); return; }
    }
    static std::vector<int> first;  // the talks that stand by themselves
    if (first.empty()) for (int i = 0; i < talkCount(); ++i) if (!followsUp(i)) first.push_back(i);
    for (int tries = 0; tries < 6; ++tries) {
        const int talk = first[size_t(deal("chatter", int(first.size())))];
        if (g_chat.follow >= 0 && talk + 1 < talkCount() && followsUp(talk + 1)) continue;  // one story at a time
        beginTalk(talk);
        return;
    }
}
// Nobody answered dispatch: one of the others does.
void someoneTakesIt() {
    if (!g_duty || chatterVolume() <= 0 || g_chat.id > 0 || !g_chat.next.empty()) return;
    if (const VoiceLine* v = findLine("r_take")) g_chat.next.push_back(v), g_chat.quietUntil = g_clock + 0.8;
}
// In the settings: how loud that is, heard right away.
double g_sampleUntil = -1;
void sampleChatter() {
    if (chatterVolume() <= 0) { hushChatter(); return; }
    g_sampleUntil = g_clock + 6;
    if (g_chat.id <= 0 && g_chat.next.empty()) if (const VoiceLine* v = findLine("r_take")) g_chat.next.push_back(v);
}
void runChatter() {  // every frame
    Chatter& c = g_chat;
    const float v = chatterVolume();
    const bool on = v > 0 && (g_duty || g_clock < g_sampleUntil);
    if (c.id > 0) {
        if (!on) hushChatter();
        if (c.fadeAt >= 0) {
            const float left = 1 - float((g_clock - c.fadeAt) / 0.25);
            if (left > 0) { audioVolume(c.id, c.volume * left); return; }
            audioStop(c.id);
            c.id = 0, c.fadeAt = -1, c.at = g_clock + 12 + randomInt(15);
        } else if (audioPlaying(c.id) <= 0 || g_clock > c.until + 6) {
            c.id = 0, c.quietUntil = g_clock + 0.2 + randomInt(60) / 100.0;
            if (c.next.empty()) c.at = g_clock + 14 + randomInt(34);
        } else if (v != c.volume) audioVolume(c.id, c.volume = v);
        return;
    }
    if (!on) { c.next.clear(), c.at = -1; return; }
    if (g_duty && holdTheAir()) { c.next.clear(), c.at = std::max(c.at, g_clock + 15); return; }
    if (g_radio.now || !g_radio.next.empty()) { c.quietUntil = std::max(c.quietUntil, g_clock + 1.2), c.at = std::max(c.at, g_clock + 4); return; }
    if (g_clock < c.quietUntil) return;
    if (c.next.empty()) {
        if (!g_duty) return;
        if (c.at < 0) c.at = g_clock + 12 + randomInt(14);
        if (g_clock >= c.at) nextTalk();
        return;
    }
    const VoiceLine& l = *c.next.front();
    c.next.pop_front();
    c.volume = v, c.fadeAt = -1, c.until = g_clock + talkTime(l.text);
    c.id = playVoice(l, v);
    if (c.id <= 0) c.next.clear(), c.at = g_clock + 60;
}
