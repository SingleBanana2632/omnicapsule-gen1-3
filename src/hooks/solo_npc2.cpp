/*
 * GB Solo Legacy — PNJ d'échange de 2e génération (Or / Argent / Cristal).
 *
 * Au 1er étage des Centres Pokémon, la réceptionniste du Centre Troc demande
 * « Voulez-vous échanger ? » (script du jeu), puis appelle le special
 * SetBitsForLinkTradeRequest. On remplace ce special : comme en Gen 1, une
 * routine écrite en WRAM (équipe adverse, libre hors combat) fait tourner les
 * routines du jeu (PrintText, YesNoBox, SelectMonFromParty, sauvegarde...),
 * et rappelle le special entre chaque étape. À la fin, la position du script
 * est redirigée vers « closetext ; end » pour terminer proprement.
 *
 *   pile à l'entrée (FarCall_hl) : [sp]   retour dans FarCall_hl
 *                                  [sp+2] banque sauvegardée
 *                                  [sp+4] retour de l'appelant (Special)
 */
#include "hook_config.h"
#include "solo_asm.h"
#include "solo_gen1.h"
#include "solo_npc.h"
#include "solo_trade_evo.h"

#include <stdio.h>
#include <string.h>

extern "C" {
#include "gbrt_native_patch.h"
#include "platform_sdl.h"
}

using namespace solo;

namespace {

constexpr uint8_t MAIL_FIRST = 0x9E;
constexpr uint8_t MAIL_LAST = 0xBD;

struct Ram2 {
    uint16_t loop, loop_ret, result, end_script, step, text;
};

Ram2 layout2(const Symbols2& s) {
    const uint16_t b = s.wOTPartyMons; /* 420 octets libres hors combat */
    return {b, (uint16_t)(b + 6), (uint16_t)(b + 0x10), (uint16_t)(b + 0x12), (uint16_t)(b + 0x18),
            (uint16_t)(b + 0x60)};
}

void wr(GBContext* ctx, uint16_t a, const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++) gb_write8(ctx, (uint16_t)(a + i), p[i]);
}
void wr(GBContext* ctx, uint16_t a, const std::vector<uint8_t>& v) { wr(ctx, a, v.data(), v.size()); }
void rd(GBContext* ctx, uint16_t a, uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++) p[i] = gb_read8(ctx, (uint16_t)(a + i));
}

enum Phase2 {
    P2_IDLE, P2_INTRO, P2_CHOOSE, P2_REMOVED, P2_DEPOSIT_SAVED,
    P2_ASK_TAKEBACK, P2_CLAIM_INTRO, P2_CLAIM_GIVEN, P2_CLAIM_SAVED,
};

struct Npc2 {
    int game = -1;
    Phase2 phase = P2_IDLE;
    uint8_t count_before = 0;
} g_npc2;

class Desk {
public:
    Desk(GBContext* ctx, int game) : ctx_(ctx), s_(symbols2(game)), ram_(layout2(s_)) {}

    void install() {
        Asm a;
        a.farcall2(s_.SetBitsForLinkTradeRequest);
        a.jp(ram_.step);
        wr(ctx_, ram_.loop, a.b);
        const uint8_t end_script[2] = {0x49 /* closetext */, 0x91 /* end */};
        wr(ctx_, ram_.end_script, end_script, 2);
    }
    uint8_t result() const { return gb_read8(ctx_, ram_.result); }
    const Ram2& ram() const { return ram_; }

    void step_text(const std::vector<uint8_t>& t) {
        Asm a;
        print(a, t);
        a.jp(ram_.loop);
        commit(a);
    }
    void step_yes_no(const std::vector<uint8_t>& t) {
        Asm a;
        print(a, t);
        a.call(s_.YesNoBox);
        a.sbc_a(); /* 0 = OUI, $FF = NON */
        a.st_a(ram_.result);
        a.jp(ram_.loop);
        commit(a);
    }
    void step_party_menu(const std::vector<uint8_t>& t) {
        Asm a;
        print(a, t);
        a.farcall2(s_.SelectMonFromParty);
        a.ld_a(0xFF);
        a.jr_c(3);
        a.ld_a_mem(s_.wCurPartyMon);
        a.st_a(ram_.result);
        a.jp(ram_.loop);
        commit(a);
    }
    void step_remove_then_text(int index, const std::vector<uint8_t>& t) {
        Asm a;
        a.ld_a((uint8_t)index);
        a.st_a(s_.wCurPartyMon);
        a.xor_a();
        a.st_a(s_.wPokemonWithdrawDepositParameter); /* REMOVE_PARTY */
        a.farcall2(s_.RemoveMonFromPartyOrBox);
        print(a, t);
        a.jp(ram_.loop);
        commit(a);
    }
    void step_cry_then_text(uint8_t species, const std::vector<uint8_t>& t) {
        Asm a;
        a.ld_a(species);
        a.call(s_.PlayMonCry);
        print(a, t);
        a.jp(ram_.loop);
        commit(a);
    }
    /* Sauvegarde du jeu (« SAUVEGARDE EN COURS... » puis « ... a sauvegardé »). */
    void step_save() {
        Asm a;
        a.farcall2(s_.SaveWithText);
        a.jp(ram_.loop);
        commit(a);
    }
    /* Dernier texte puis fin du script (closetext ; end). */
    void step_end(const std::vector<uint8_t>& t) {
        Asm a;
        print(a, t);
        a.call(s_.WaitButton);
        a.ld_a((uint8_t)(ram_.end_script & 0xFF));
        a.st_a(s_.wScriptPos);
        a.ld_a((uint8_t)(ram_.end_script >> 8));
        a.st_a((uint16_t)(s_.wScriptPos + 1));
        a.ret(); /* retour du special vers le moteur de script */
        commit(a);
        g_npc2.phase = P2_IDLE;
    }

private:
    void print(Asm& a, const std::vector<uint8_t>& t) {
        std::vector<uint8_t> text = t;
        if (text.size() > 0x100) text.resize(0x100);
        wr(ctx_, ram_.text, text);
        a.ld_hl(ram_.text);
        a.call(s_.PrintText);
    }
    void commit(const Asm& a) {
        if (a.b.size() > 0x48) fprintf(stderr, "[SOLO] étape Gen 2 trop longue (%zu)\n", a.b.size());
        wr(ctx_, ram_.step, a.b);
    }
    GBContext* ctx_;
    const Symbols2& s_;
    Ram2 ram_;
};

uint8_t party_count(GBContext* ctx, const Symbols2& s) { return gb_read8(ctx, s.wPartyCount); }

Mon read_party_mon(GBContext* ctx, const Symbols2& s, int i) {
    Mon m;
    m.gen = 2;
    rd(ctx, (uint16_t)(s.wPartyMons + i * PARTYMON2_LENGTH), m.data, PARTYMON2_LENGTH);
    rd(ctx, (uint16_t)(s.wPartyMonOTs + i * NAME_LENGTH), m.ot, NAME_LENGTH);
    rd(ctx, (uint16_t)(s.wPartyMonNicknames + i * NAME_LENGTH), m.nick, NAME_LENGTH);
    return m;
}

void write_party_mon(GBContext* ctx, const Symbols2& s, int i, const Mon& m) {
    gb_write8(ctx, (uint16_t)(s.wPartySpecies + i), (uint8_t)m.species());
    wr(ctx, (uint16_t)(s.wPartyMons + i * PARTYMON2_LENGTH), m.data, PARTYMON2_LENGTH);
    wr(ctx, (uint16_t)(s.wPartyMonOTs + i * NAME_LENGTH), m.ot, NAME_LENGTH);
    wr(ctx, (uint16_t)(s.wPartyMonNicknames + i * NAME_LENGTH), m.nick, NAME_LENGTH);
    const uint8_t dex = (uint8_t)m.species();
    if (dex >= 1 && dex <= 251) {
        const uint16_t byte = (uint16_t)((dex - 1) / 8);
        const uint8_t bit = (uint8_t)(1u << ((dex - 1) % 8));
        gb_write8(ctx, (uint16_t)(s.wPokedexCaught + byte), gb_read8(ctx, (uint16_t)(s.wPokedexCaught + byte)) | bit);
        gb_write8(ctx, (uint16_t)(s.wPokedexSeen + byte), gb_read8(ctx, (uint16_t)(s.wPokedexSeen + byte)) | bit);
    }
}

void flush_save(GBContext* ctx) {
    const bool ok = gb_context_save_ram(ctx);
    fprintf(stderr, "[omnicapsule] Gen 2 save flushed to disk: %s\n", ok ? "OK" : "FAILED");
}

std::vector<uint8_t> t_come_again() { return TextBuilder().text("Please come again!").done(); }

void begin(Desk& d, GBContext* ctx, int game) {
    (void)ctx;
    g_npc2 = Npc2();
    g_npc2.game = game;
    d.install();
    g_npc2.phase = P2_INTRO;
    d.step_text(TextBuilder()
                    .text("Welcome to the")
                    .line("SOLO TRADE DESK!")
                    .para("I can evolve any")
                    .line("#MON that")
                    .cont("evolves by trade.")
                    .prompt());
}

void resume(Desk& d, GBContext* ctx, int game) {
    const Symbols2& s = symbols2(game);
    const uint8_t res = d.result();
    if (g_npc2.game != game) g_npc2.phase = P2_IDLE;

    switch (g_npc2.phase) {
        case P2_INTRO:
            if (party_count(ctx, s) == 0) {
                d.step_end(t_come_again());
                return;
            }
            g_npc2.phase = P2_CHOOSE;
            d.step_party_menu(TextBuilder().text("Which #MON").line("should evolve?").done());
            return;
        case P2_CHOOSE: {
            const uint8_t count = party_count(ctx, s);
            if (res == 0xFF || res >= count) {
                d.step_end(t_come_again());
                return;
            }
            if (gb_read8(ctx, (uint16_t)(s.wPartySpecies + res)) == EGG_SPECIES) {
                d.step_end(TextBuilder().text("An EGG cannot").line("evolve by trade.").done());
                return;
            }
            Mon m = read_party_mon(ctx, s, res);
            if (m.data[MON2_ITEM] >= MAIL_FIRST && m.data[MON2_ITEM] <= MAIL_LAST) {
                d.step_end(TextBuilder().text("Please remove the").line("MAIL first.").done());
                return;
            }
            const TradeEvoResult ev = trade_evolve_gen2(&m, game, ctx->rom, ctx->rom_size);
            if (ev.blocked_by_everstone) {
                d.step_end(TextBuilder().name(m.nick).text(" is holding").line("an EVERSTONE!").done());
                return;
            }
            if (!ev.evolved) {
                d.step_end(TextBuilder()
                               .name(m.nick)
                               .text(" cannot")
                               .line("evolve by trade")
                               .cont("right now.")
                               .done());
                return;
            }
            write_party_mon(ctx, s, res, m);
            fprintf(stderr, "[omnicapsule] Gen 2 solo trade evolution: %s -> %s\n", ev.old_species_name.c_str(),
                    ev.new_species_name.c_str());
            g_npc2.phase = P2_CLAIM_GIVEN;
            d.step_cry_then_text(ev.new_species,
                                 TextBuilder()
                                     .text("Congratulations!")
                                     .para("Your ")
                                     .text(ev.old_species_name)
                                     .line("evolved into")
                                     .cont(ev.new_species_name + "!")
                                     .prompt());
            return;
        }
        case P2_CLAIM_GIVEN:
            g_npc2.phase = P2_CLAIM_SAVED;
            d.step_save();
            return;
        case P2_CLAIM_SAVED:
            flush_save(ctx);
            d.step_end(t_come_again());
            return;
        default:
            d.step_end(t_come_again());
            return;
    }
}

uint16_t g_anim_end_ret = 0; /* adresse de retour du farcall SplashScreen de fin */

/* Routine d'animation en WRAM : animation d'échange du jeu (avec sa musique),
 * puis les évolutions comme après un vrai échange (textes et animation
 * d'évolution du jeu), et enfin le signal de fin (farcall SplashScreen). Les
 * données (textes text_far, surnoms) suivent le code. */
std::vector<uint8_t> build_anim2(const Symbols2& s, uint16_t base, const TradeAnimRequest& q, uint16_t* end_ret) {
    constexpr uint8_t SFX_CAUGHT_MON = 0x02;
    auto text_far = [](std::vector<uint8_t>& d, SoloFar t) {
        d.push_back(0x16); /* TX_FAR */
        d.push_back((uint8_t)(t.addr & 0xFF));
        d.push_back((uint8_t)(t.addr >> 8));
        d.push_back(t.bank);
        d.push_back(0x50); /* text_end */
    };
    std::vector<uint8_t> data;
    text_far(data, s._EvolvingText);
    text_far(data, s._CongratulationsYourPokemonText);
    text_far(data, s._EvolvedIntoText);
    for (const auto& ev : q.evo) data.insert(data.end(), ev.nick, ev.nick + NAME_LENGTH);
    Asm a;
    for (int pass = 0; pass < 2; pass++) {
        const uint16_t d = (uint16_t)(base + (pass ? a.b.size() : 0));
        a = Asm();
        a.farcall2(s.TradeAnimation);
        for (int k = 0; k < 2; k++) {
            const auto& ev = q.evo[k];
            if (!ev.from || !ev.to) continue;
            a.ld_a(ev.from);
            a.st_a(s.wEvolutionOldSpecies);
            a.ld_a(ev.to);
            a.st_a(s.wEvolutionNewSpecies);
            a.ld_a(1);
            a.st_a(s.wForceEvolution); /* pas d'annulation avec B */
            a.ld_hl((uint16_t)(d + 15 + k * NAME_LENGTH));
            a.ld_de(s.wStringBuffer2);
            a.ld_bc(NAME_LENGTH);
            a.call(s.CopyBytes);
            a.ld_hl(d);
            a.call(s.PrintText); /* « What? KADABRA is evolving! » */
            a.ld_c(50);
            a.call(s.DelayFrames);
            a.call(s.ClearSprites);
            a.farcall2(s.EvolutionAnimation);
            a.call(s.ClearSprites);
            a.ld_hl((uint16_t)(d + 5));
            a.call(s.PrintText); /* « Congratulations! Your KADABRA » */
            a.ld_a(ev.to);
            a.st_a(s.wNamedObjectIndex);
            a.call(s.GetPokemonName);
            a.ld_hl((uint16_t)(d + 10));
            a.call(s.PrintTextboxText); /* « evolved into ALAKAZAM! » */
            a.ld_de(0);                 /* MUSIC_NONE */
            a.call(s.PlayMusic);
            a.ld_de(SFX_CAUGHT_MON);
            a.call(s.PlaySFX);
            a.call(s.WaitSFX);
            a.ld_c(40);
            a.call(s.DelayFrames);
        }
        a.farcall2(s.SplashScreen); /* signal de fin */
        *end_ret = (uint16_t)(base + a.b.size());
        a.call(s.DelayFrame);
        a.jr(-5);
    }
    a.b.insert(a.b.end(), data.begin(), data.end());
    return a.b;
}

}  // namespace

GBNativeReplaceResult solo2_trade_desk(GBNativeCall* call, int game) {
    if (!hooks_config().solo_trade) return gb_native_call_original(call);
    GBContext* ctx = gb_native_context(call);
    Desk d(ctx, game);
    const uint16_t entry_sp = ctx->sp;
    const uint16_t caller_ret = gb_read16(ctx, (uint16_t)(entry_sp + 4));
    if (caller_ret == d.ram().loop_ret) {
        resume(d, ctx, game);
        gb_ret(ctx);
    } else {
        begin(d, ctx, game);
        gb_ret(ctx);
        gb_write16(ctx, (uint16_t)(entry_sp + 4), d.ram().step);
    }
    gb_tick(ctx, 24);
    return GB_NATIVE_REPLACE_HANDLED;
}

GBNativeReplaceResult solo2_play_intro(GBNativeCall* call, int game) {
    GBContext* ctx = gb_native_context(call);
    const Symbols2& s = symbols2(game);
    const Ram2 ram = layout2(s);
    const uint16_t entry_sp = ctx->sp;
    const uint16_t caller_ret = gb_read16(ctx, (uint16_t)(entry_sp + 4));
    if (g_anim_end_ret && caller_ret == g_anim_end_ret) {
        mark_trade_animation_finished();
        gb_platform_request_exit(GB_PLATFORM_EXIT_RETURN_TO_LAUNCHER);
        gb_ret(ctx);
        gb_tick(ctx, 24);
        return GB_NATIVE_REPLACE_HANDLED;
    }
    const TradeAnimRequest& q = current_trade_animation();
    gb_write8(ctx, s.wPlayerTrademonSpecies, q.left_species);
    wr(ctx, s.wPlayerTrademonSenderName, q.left_trainer, NAME_LENGTH);
    wr(ctx, s.wPlayerTrademonOTName, q.left_ot, NAME_LENGTH);
    wr(ctx, s.wPlayerTrademonDVs, q.left_dvs, 2);
    wr(ctx, s.wPlayerTrademonID, q.left_otid, 2);
    gb_write8(ctx, s.wOTTrademonSpecies, q.right_species);
    wr(ctx, s.wOTTrademonSenderName, q.right_trainer, NAME_LENGTH);
    wr(ctx, s.wOTTrademonOTName, q.right_ot, NAME_LENGTH);
    wr(ctx, s.wOTTrademonDVs, q.right_dvs, 2);
    wr(ctx, s.wOTTrademonID, q.right_otid, 2);

    wr(ctx, ram.loop, build_anim2(s, ram.loop, q, &g_anim_end_ret)); /* < 300 octets sur 420 */
    gb_ret(ctx);
    gb_write16(ctx, (uint16_t)(entry_sp + 4), ram.loop);
    gb_tick(ctx, 24);
    return GB_NATIVE_REPLACE_HANDLED;
}
