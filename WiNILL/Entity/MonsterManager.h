#pragma once
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include "Monster.h"
#include "RangedMob.h"
#include "SpaceRules.h"
#include "PassiveHooks.h"   // EnemyRemoved: a capsule that hatches is not a kill
#include "../System/GameLog.h"
#include "../Core/Meta.h"     // shop upgrades on player hits
#include "../System/Audio.h"
#include "RegulusBeamLook.h"   // how a fired Regulus laser looks
#include "RegulusWave.h"       // nightmare Regulus royal wave

class MonsterManager {
public:
    std::vector<Monster*>   monsters;
    std::vector<RangedMob*> rangedMobs;
    int spawnScreenW = 1280, spawnScreenH = 720;   // last arena size the spawner used (for summoned Scopes)

    // Afterglow of an instant Regulus shield laser: fixed endpoints captured
    // at the shot, purely visual (the shield is already granted).
    struct RegulusBeam {
        float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
        float age = 0.0f;
        int buff = 0;   // Monster::REGULUS_BUFF_*: picks the colour
    };
    std::vector<RegulusBeam> regulusBeams;
    // Phase 2: a chosen laser waits REGULUS_WARN_TIME with its line shown,
    // then fires along that same line (targets are checked again then).
    struct RegulusPending {
        Monster* mob = nullptr;
        RangedMob* ranged = nullptr;
        int buff = 0;
        float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
        float left = 0.0f;
        float warn = Monster::REGULUS_WARN_TIME;   // the whole warning, for the drawing
        float bodyRadius = 0.0f;
        bool harmless = false;   // EASY: the line is only shown
    };
    std::vector<RegulusPending> regulusPending;
    std::vector<regulus_wave::Wave> regulusWaves;   // nightmare royal waves
    // The player's recent velocity (smoothed), for the phase-3 strike lead.
    glm::vec2 regulusLastPlayer{0.0f};
    glm::vec2 regulusPlayerVel{0.0f};
    bool regulusHasLastPlayer = false;

    static bool RegulusBuffable(const Monster& m) {
        return m.alive && m.kind != MobKind::REGULUS && !IsBossMob(m.kind);
    }

    void TickRegulusBuffs(float dt) {
        for (auto* m : monsters) {
            if (m->regulusSpeedAge >= 0.0f) m->regulusSpeedAge += dt;
            if (m->regulusStealthAge >= 0.0f) m->regulusStealthAge += dt;
        }
    }

    // source: the NORMA window space the hit comes from (SpaceRules.h).
    // Player weapons default to the player's space; a target in another
    // space takes nothing.
    // hitDirX/Y: a critical shot's travel direction, if there is one (elite hit dent).
    float ApplyDamage(Monster& target, float damage,
                      int source = space::kPlayerSource,
                      float hitDirX = 0.0f, float hitDirY = 0.0f) {
        if (!space::Reaches(source, target.worldX, target.worldY)) return 0.0f;
        // Shop upgrades on the player's own hits (Elite / Boss Damage, Last Stand).
        if (source == space::kPlayerSource)
            damage *= MetaPlayerHitMult(IsEliteMob(target.kind), IsBossMob(target.kind));
        const bool opening = target.InOpening();
        const float dealt = target.ApplyDamage(damage);
        gamelog::Dealt(MobKindName(target.kind), dealt);
        gamelog::FightDealt(&target, dealt, opening);
        if (dealt > 0.0f && target.alive && IsEliteMob(target.kind))
            target.EliteHitFeel(hitDirX, hitDirY);
        HandleShieldBreak(target);
        return dealt;
    }

    float ApplyDamage(RangedMob& target, float damage,
                      int source = space::kPlayerSource) {
        if (!space::Reaches(source, target.worldX, target.worldY)) return 0.0f;
        if (source == space::kPlayerSource) damage *= MetaPlayerHitMult(false, false);
        const float dealt = target.ApplyDamage(damage);
        gamelog::Dealt("SCOPE", dealt);
        HandleShieldBreak(target);
        return dealt;
    }

    ~MonsterManager() { Clear(); }

    // 스폰 영역의 모서리에서 무작위 한 점 (aX,aY = 영역 원점 / aW,aH = 영역 크기)
    //   폴리모프 2페이즈처럼 줌아웃되면 확장된 영역 모서리에서 스폰하도록 영역을 넘김
    static void EdgePoint(float aX, float aY, int aW, int aH, float& sx, float& sy) {
        if (aW < 1) aW = 1; if (aH < 1) aH = 1;
        float padding = 150.0f;
        switch (rand() % 4) {
        case 0:  sx = aX + (float)(rand() % aW); sy = aY - padding;             break;
        case 1:  sx = aX + (float)(rand() % aW); sy = aY + aH + padding;        break;
        case 2:  sx = aX - padding;              sy = aY + (float)(rand() % aH);break;
        default: sx = aX + aW + padding;         sy = aY + (float)(rand() % aH);break;
        }
    }

    void SpawnMob(int screenW, int screenH, int cap = 100, float hpMul = 1.0f,
                  float aX = 0.0f, float aY = 0.0f, int aW = -1, int aH = -1) {
        spawnScreenW = screenW; spawnScreenH = screenH;
        if ((int)monsters.size() >= cap) return;
        if (aW < 0) aW = screenW; if (aH < 0) aH = screenH;
        float sx, sy; EdgePoint(aX, aY, aW, aH, sx, sy);
        Monster* nm = new Monster(sx, sy, hpMul);
        monsters.push_back(nm);
    }

    // hpMult: 원거리 몹 HP 배율 (디버프). maxCount: 최대 동시 존재량
    void SpawnRangedMob(int screenW, int screenH,
                        float hpMult = 1.0f, int maxCount = 5,
                        float aX = 0.0f, float aY = 0.0f, int aW = -1, int aH = -1) {
        spawnScreenW = screenW; spawnScreenH = screenH;
        if ((int)rangedMobs.size() >= maxCount) return;
        if (aW < 0) aW = screenW; if (aH < 0) aH = screenH;
        float sx, sy; EdgePoint(aX, aY, aW, aH, sx, sy);
        RangedMob* rm = new RangedMob(sx, sy, screenW, screenH);
        rm->hp *= hpMult;
        rangedMobs.push_back(rm);
    }

    // Nearest living enemy to (fromX, fromY), anywhere on the field.
    bool FindNearestEnemy(float fromX, float fromY,
                          float& targetX, float& targetY) const {
        float nearestDistanceSq = 1e18f;
        bool found = false;
        auto consider = [&](float x, float y) {
            const float dx = x - fromX;
            const float dy = y - fromY;
            const float distanceSq = dx * dx + dy * dy;
            if (distanceSq < nearestDistanceSq) {
                nearestDistanceSq = distanceSq;
                targetX = x;
                targetY = y;
                found = true;
            }
        };
        for (const auto* monster : monsters)
            if (monster->alive) consider(monster->worldX, monster->worldY);
        for (const auto* ranged : rangedMobs)
            if (ranged->alive) consider(ranged->worldX, ranged->worldY);
        return found;
    }

    // Higher-tier enemies keep their position when colliding with lower-tier
    // enemies. The lighter enemy receives the separation displacement instead
    // of making the important target visibly jitter or stall.
    static int CollisionTier(const Monster* m) {
        if (!m) return 0;
        if (m->LynxHoldsPosition()) return 99;
        if (m->QuasarHoldsPosition()) return 99;     // a Quasar in its attack cannot be pushed by anything
        int tier = 0;
        switch (m->kind) {
        case MobKind::NORMA:    tier = 5; break;   // nothing pushes the boss
        case MobKind::CAELUM:   tier = 5; break;
        case MobKind::GENESIS:  tier = 4; break;
        case MobKind::LYNX:   tier = 2; break;
        case MobKind::GRAVIS:   tier = 3; break;
        case MobKind::QUASAR:   tier = 4; break;
        case MobKind::HOROLOGIUM: tier = 4; break;
        case MobKind::REGULUS:  tier = 3; break;
        case MobKind::MAGNETAR: tier = 3; break;
        case MobKind::GIMBAL:   tier = 2; break;
        case MobKind::ANTARES:  tier = 2; break;
        default:                tier = 0; break;
        }
        return tier;
    }

    // Two Antares that touch trade velocity along the contact normal (equal
    // masses) and leave faster; the speed stays under ANTARES_MAX_SPEED. A
    // resting one is knocked into a run.
    static glm::vec2 AntaresVelocity(const Monster& m) {
        using S = Monster::AntaresState;
        const bool moving = m.antaresState == S::CHASE || m.antaresState == S::SKID;
        return moving ? glm::vec2(m.antaresHeadingX, m.antaresHeadingY) * m.antaresMoveSpeed
                      : glm::vec2(0.0f);
    }
    static void SetAntaresVelocity(Monster& m, glm::vec2 v) {
        using S = Monster::AntaresState;
        const float len = glm::length(v);
        if (len < 0.001f) return;
        m.antaresHeadingX = v.x / len;
        m.antaresHeadingY = v.y / len;
        m.antaresMoveSpeed = std::clamp(len * Monster::ANTARES_BOUNCE_BOOST,
                                        Monster::ANTARES_BOUNCE_MIN_SPEED,
                                        Monster::AntaresTopSpeed());
        m.antaresState = S::CHASE;
        m.antaresStateTimer = 0.0f;
    }
    void ResolveAntaresCollisions() {
        for (size_t i = 0; i < monsters.size(); ++i) {
            Monster* a = monsters[i];
            if (a->kind != MobKind::ANTARES || !a->alive || a->thrownPhase != 0 ||
                !a->antaresInArena) continue;
            for (size_t j = i + 1; j < monsters.size(); ++j) {
                Monster* b = monsters[j];
                if (b->kind != MobKind::ANTARES || !b->alive || b->thrownPhase != 0 ||
                    !b->antaresInArena) continue;
                if (a->antaresBounceCd > 0.0f || b->antaresBounceCd > 0.0f) continue;
                const glm::vec2 d(b->worldX - a->worldX, b->worldY - a->worldY);
                const float reach = 26.0f * (a->sizeScale + b->sizeScale);
                const float dist = glm::length(d);
                if (dist >= reach || dist < 0.001f) continue;
                const glm::vec2 n = d / dist;
                const glm::vec2 va = AntaresVelocity(*a), vb = AntaresVelocity(*b);
                const float closing = glm::dot(va - vb, n);
                if (closing <= 0.0f) continue;   // already moving apart (or both still)
                // Nightmare: fragments that clash hard leave a ring that bursts
                // where they met (AntaresWake.h).
                if (elite_diff::AntaresWake((int)g_Difficulty) &&
                    (a->antaresGen >= 1 || b->antaresGen >= 1) &&
                    closing >= antares_wake::kClashSpeed)
                    antares_wake::AddClash((a->worldX + b->worldX) * 0.5f, (a->worldY + b->worldY) * 0.5f,
                                           a->antaresFamily, std::min(a->antaresGen, b->antaresGen));
                SetAntaresVelocity(*a, va - n * closing);
                SetAntaresVelocity(*b, vb + n * closing);
                // Nightmare: each one that leaves fast throws its scatter fan.
                {
                    const float cx = (a->worldX + b->worldX) * 0.5f, cy = (a->worldY + b->worldY) * 0.5f;
                    a->TryAntaresScatter(cx, cy);
                    b->TryAntaresScatter(cx, cy);
                }
                const float push = (reach - dist) * 0.5f;
                a->worldX -= n.x * push; a->worldY -= n.y * push;
                b->worldX += n.x * push; b->worldY += n.y * push;
                a->antaresBounceCd = b->antaresBounceCd = Monster::ANTARES_BOUNCE_COOLDOWN;
                Audio::Play(Audio::Cue::EliteAntaresImpact);
            }
        }
    }

    // Queued nightmare scatter fans (walls this frame or last, Antares
    // clashes just now) become enemy shots.
    static void FireAntaresScatters(std::vector<Bullet>& bullets) {
        for (const antares_wake::Scatter& f : antares_wake::g.scatters) {
            const float base = atan2f(f.dirY, f.dirX);
            for (const antares_wake::ScatterShot& sh : antares_wake::ScatterShots()) {
                const float a = base + sh.angle;
                Bullet shot(f.x, f.y, f.x + cosf(a) * 100.0f, f.y + sinf(a) * 100.0f);
                shot.isEnemy = true;
                shot.homing = false;
                shot.speed = sh.speed;
                shot.enemyDmg = antares_wake::kScatterDamage;
                shot.sizeScale = sh.fast ? 0.95f : 1.2f;
                shot.color = sh.fast ? glm::vec3(1.0f, 0.86f, 0.55f) : glm::vec3(1.0f, 0.55f, 0.22f);
                bullets.push_back(shot);
            }
        }
        antares_wake::g.scatters.clear();
    }

    // A killed Antares below ANTARES_MAX_GEN releases smaller ones (one
    // generation down) that fly apart on its last heading. Silent clears
    // (noBlast) release nothing.
    void SpawnAntaresSplits() {
        const size_t count = monsters.size();
        for (size_t i = 0; i < count; ++i) {
            Monster* m = monsters[i];
            if (m->kind != MobKind::ANTARES || m->alive || m->antaresSplit) continue;
            m->antaresSplit = true;
            if (m->noBlast || m->antaresGen >= Monster::AntaresMaxGen()) continue;
            Audio::Play(Audio::Cue::EliteAntaresSplit);
            const int gen = m->antaresGen + 1;
            const float base = atan2f(m->antaresHeadingY, m->antaresHeadingX) + 1.5707963f;
            for (int k = 0; k < Monster::ANTARES_SPLIT_COUNT; ++k) {
                const float a = base + (float)k * 6.2831853f / (float)Monster::ANTARES_SPLIT_COUNT;
                const float offset = 34.0f * powf(Monster::ANTARES_CHILD_SCALE, (float)m->antaresGen);
                auto* c = new Monster(m->worldX + cosf(a) * offset, m->worldY + sinf(a) * offset,
                                      m->antaresHpMult);
                c->MakeKind(MobKind::ANTARES);
                c->antaresFamily = m->antaresFamily;
                c->antaresGen = gen;
                c->sizeScale *= powf(Monster::ANTARES_CHILD_SCALE, (float)gen);
                c->hp = c->hp / Monster::ANTARES_ELITE_HP_MULT * powf(Monster::ANTARES_CHILD_HP, (float)gen);
                c->eliteMaxHp = c->hp;
                c->antaresInArena = true;
                c->antaresHeadingX = cosf(a);
                c->antaresHeadingY = sinf(a);
                c->antaresMoveSpeed = 320.0f;
                c->antaresBounceCd = Monster::ANTARES_BOUNCE_COOLDOWN;
                c->antaresTrail.fill(glm::vec3(c->worldX, c->worldY, c->antaresVisualAngle));
                monsters.push_back(c);
            }
        }
    }

    // A killed TRIANGULUM freezes and shakes for kHoldTime (its death effect),
    // then lets out its three caged Swarms: each is shoved from its cage spot
    // to a random landing spot within kScatterRadius, then chases. Silent clears
    // (noBlast) release nothing. The shove reuses the hit-stun knockback.
    void SpawnTriangulumChildren() {
        const size_t count = monsters.size();
        for (size_t i = 0; i < count; ++i) {
            Monster* m = monsters[i];
            if (m->kind != MobKind::TRIANGULUM || m->alive || m->triangulumReleased) continue;
            if (m->noBlast) { m->triangulumReleased = true; continue; }
            if (!m->exploded) continue;                                   // kill not processed yet
            if (m->deathEffectTimer >= 0.0f && m->deathEffectTimer < triangulum::kHoldTime) continue;
            m->triangulumReleased = true;
            Audio::Play(Audio::Cue::EnemyTrigonShatter);
            for (int k = 0; k < triangulum::kChildCount; ++k) {
                float offX, offY;
                triangulum::ScatterOffset(k, m->triangulumSpin, (float)rand() / (float)RAND_MAX * 2.0f - 1.0f,
                                          (float)rand() / (float)RAND_MAX, offX, offY);
                const float dist = std::sqrt(offX * offX + offY * offY);
                const float dirX = offX / dist, dirY = offY / dist;
                auto* c = new Monster(m->worldX + dirX * triangulum::kOrbitRadius,
                                      m->worldY + dirY * triangulum::kOrbitRadius,
                                      m->triangulumChildHpMult);
                c->MakeKind(MobKind::SWARM);
                c->color = Monster::GENESIS_CONTROLLED_COLOR;   // the same pink as the Swarms Genesis throws
                c->hp *= triangulum::kChildHpMult;
                const float speed = (dist - triangulum::kOrbitRadius) / triangulum::kBurstTime;
                c->hitStunTimer = triangulum::kBurstTime;
                c->hitKnockX = dirX * speed;
                c->hitKnockY = dirY * speed;
                monsters.push_back(c);
            }
            const float radius = MobDeathParticleRadius(18.0f * m->sizeScale);
            EnemyParticleBurst burst;
            burst.count = 22; burst.life = 0.45f;
            burst.startRadius = 0.30f; burst.jitter = 0.40f;
            burst.speedMin = radius * 2.0f; burst.speedMax = radius * 3.6f;
            burst.sizeMin = 2.0f; burst.sizeMax = 5.0f;
            burst.colorLift = 0.40f;
            SpawnEnemyParticleBurst(m->worldX, m->worldY, m->color, radius, burst, false);
        }
    }

    void UpdateDeathEffects(float delta) {
        for (auto* mob : monsters) mob->UpdateDeathEffect(delta);
    }

    // mobSpeedMult: 잡몹 추가 속도 배율 (디버프)
    // rmobMoveMult : 원거리 몹 lerp 가속 (rmobDelayMult <1 → 더 빠름 → moveMult >1)
    void UpdateAll(float playerCX, float playerCY, float dt,
                   float& playerHP, std::vector<Bullet>& bullets,
                   float mobSpeedMult = 1.0f, float rmobMoveMult = 1.0f,
                   float rotorHpMult = 1.0f,
                   float gateWX = -1.0f, float gateWY = -1.0f,
                   float gateWW = -1.0f, float gateWH = -1.0f,
                   const glm::vec4& attackBounds = glm::vec4(0.0f)) {
        TickRegulusBuffs(dt);
        // A dead MIRA's zone keeps hurting where it fell.
        const bool miraWasIn = mira::g_weaken > 0.0f;
        horologium::Tick(dt);   // HOROLOGIUM freeze / tempo wear off unless the clock holds them
        {   // Nightmare Antares clash rings burst on their own clock.
            const antares_wake::TickOut w =
                antares_wake::Tick(dt, playerCX, playerCY, 10.0f * g_PlayerSizeMult);
            if (w.clashBurst) {
                gamelog::FightOverlay("WAKE_CLASH");
                Audio::Play(Audio::Cue::EliteAntaresImpact);
            }
            if (w.clashDamage > 0.0f) HurtPlayer(playerHP, w.clashDamage, "ANTARES_CLASH");
        }
        if (mira::Tick(dt, playerCX, playerCY, g_PlayerSizeMult)) {
            HurtPlayer(playerHP, mira::kZoneDps * dt, "MIRA_ZONE");
            if (!miraWasIn) Audio::Play(Audio::Cue::EnemyMiraTouch);   // just stepped in
        }
        // Phase 3 Regulus: a buffed ally that fell since last frame exposes it.
        {
            bool buffedFell = false;
            for (auto* m : monsters)
                if (!m->alive && !m->regulusDeathSeen && m->kind != MobKind::REGULUS && m->RegulusBuffed()) {
                    m->regulusDeathSeen = true;
                    buffedFell = true;
                }
            if (buffedFell)
                for (auto* r : monsters)
                    if (r->alive && r->kind == MobKind::REGULUS && r->RegulusPhase() >= 3)
                        r->ExposeRegulus();
        }
        for (auto m : monsters) {
            // Whatever this mob does to the player only lands in its own space.
            space::HurtSourceScope hurtSource(space::SpaceAt(m->worldX, m->worldY));
            m->Update(playerCX, playerCY, dt, playerHP, mobSpeedMult * m->RegulusSpeedBuff(),
                      gateWX, gateWY, gateWW, gateWH, &bullets, attackBounds);
            if(m->kind==MobKind::GENESIS && !m->alive)
                for(auto* child:monsters) if(child->thrownOwnerId==m->genesisId && child->genesisRotorPhase==2) {
                    child->genesisRotorPhase=3; child->thrownTimer=0;
                    for(auto& p:child->antaresTrail) p=glm::vec3(child->worldX,child->worldY,child->thrownSpin);
                }
        }
        // A living MIRA is always the head of its ribbon, also on frames its own
        // Update returns early (hit-stun), so a hit never drops the joined look.
        for (auto m : monsters) {
            if (m->kind != MobKind::MIRA || !m->alive) continue;
            if (!m->miraChain) m->miraChain = mira::NewChain();
            mira::SetHead(m->miraChain, m->worldX, m->worldY);
        }

        for (auto r : rangedMobs) {
            space::HurtSourceScope hurtSource(space::SpaceAt(r->worldX, r->worldY));
            r->Update(playerCX, playerCY, dt, bullets, rmobMoveMult);
        }
        ProcessPendingShieldBreaks();

        // rotorHpMult is the Rotor-only HP upgrade; Genesis children scale
        // with the Genesis' own spawn ramp instead.
        (void)rotorHpMult;
        UpdateGenesisLaunchers(dt, playerCX, playerCY);

        // ── 소프트 콜리전 (잡몹 간) ──
        //   너무 가까우면 서로 밀어내고, 4명 이상에게 밀리면 압사 데미지
        //   summoned 몹은 더 큰 반경 (소환물 더 큼)
        ResolveMonsterCrowding(dt);
        ResolveAntaresCollisions();
        FireAntaresScatters(bullets);
        SpawnAntaresSplits();
        SpawnTriangulumChildren();

        UpdateRegulusShots(dt, playerCX, playerCY, playerHP);
        UpdateRegulusWaves(dt, playerCX, playerCY, playerHP);
        UpdateRegulusBeams(dt);
        // Death animations (Gravis collapse) run on the gameplay clock; a
        // dead mob stays until its animation ends.
        UpdateDeathEffects(dt);

        monsters.erase(
            std::remove_if(monsters.begin(), monsters.end(),
                [](Monster* m) {
                    if (!m->alive && m->scored && m->exploded &&
                        !m->DeathEffectVisible() && !m->dustPending) {
                        delete m;
                        return true;
                    }
                    return false;
                }),
            monsters.end());

        // Keep an unprocessed death until rewards and death particles exist.
        rangedMobs.erase(
            std::remove_if(rangedMobs.begin(), rangedMobs.end(),
                [](RangedMob* r) {
                    if (!r->alive && r->scored && r->exploded && r->deathScale <= 0.0f) {
                        delete r; return true;
                    }
                    return false;
                }),
            rangedMobs.end());

    }

    void Clear() {
        dummy::Clear();
        regulusBeams.clear();
        regulusPending.clear();
        regulusWaves.clear();
        mira::Reset();
        antares_wake::Reset();
        for (auto m : monsters) delete m;
        monsters.clear();
        for (auto r : rangedMobs) delete r;
        rangedMobs.clear();
    }

private:
    static float RegulusTargetTier(const Monster& mob) {
        switch (mob.kind) {
        case MobKind::GENESIS: return 4.0f;
        case MobKind::LYNX:  return 2.0f;
        case MobKind::GRAVIS:
        case MobKind::HOROLOGIUM:
        case MobKind::QUASAR:  return 3.0f;
        case MobKind::MAGNETAR: return 3.0f;
        case MobKind::GIMBAL:
        case MobKind::ANTARES: return 2.0f;
        case MobKind::ROTOR:
        case MobKind::SWARM:   return 1.0f;
        case MobKind::REGULUS: return -1.0f;
        }
        return 0.0f;
    }

    // Granted shields are independent of their Regulus, so a break only
    // clears the pending flag (particles are spawned at the hit).
    void HandleShieldBreak(Monster& target) {
        target.regulusShield.breakPending = false;
    }

    void HandleShieldBreak(RangedMob& target) {
        target.regulusShield.breakPending = false;
    }

    void ProcessPendingShieldBreaks() {
        for (auto* mob : monsters) HandleShieldBreak(*mob);
        for (auto* mob : rangedMobs) HandleShieldBreak(*mob);
    }

    static bool RegulusEligible(const EnemyShieldState& shield) {
        return !shield.acquiredOnce && shield.hp <= 0.0f;
    }

    // A mob gets at most one Regulus buff in its life (shield, speed or
    // stealth); buffs are permanent, a broken shield does not free it again.
    static bool RegulusFree(const Monster& m) { return !m.RegulusBuffed() && !m.regulusReserved; }

    // Every REGULUS_SHOT_INTERVAL a Regulus fires a volley of instant lasers at
    // up to REGULUS_VOLLEY_COUNT distinct random allies within
    // REGULUS_SHOT_RANGE that have never been buffed. Each gets one random,
    // permanent buff: a shield (until it breaks), a speed boost or a stealth
    // cloak. The buff lands on the spot; the laser colour tells which one.
    void ApplyRegulusBuff(Monster* mob, RangedMob* ranged, int buff, float tx, float ty,
                          float bodyRadius) {
        if (buff == Monster::REGULUS_BUFF_SHIELD) {
            EnemyShieldState* shield = mob ? &mob->regulusShield : &ranged->regulusShield;
            // 120% of the target's own HP at the moment of the grant.
            const float shieldHp = std::max(1.0f, mob ? mob->hp : ranged->hp) * 1.2f;
            *shield = {};
            shield->acquiredOnce = true;
            shield->hp = shield->maxHp = shieldHp;
            shield->flashTimer = MOB_HIT_FLASH_TIME;
            shield->grantTimer = SHIELD_GRANT_TIME;
            Audio::Play(Audio::Cue::EliteRegulusShield);
        } else if (buff == Monster::REGULUS_BUFF_SPEED) {
            mob->regulusSpeedAge = 0.0f;
        } else {
            mob->regulusStealthAge = 0.0f;
        }
        SpawnRegulusShieldGrantParticles(tx, ty, bodyRadius, Monster::RegulusBuffColor(buff));
    }

    bool StillHere(const Monster* m) const {
        for (auto* x : monsters) if (x == m) return x->alive;
        return false;
    }
    bool StillHere(const RangedMob* r) const {
        for (auto* x : rangedMobs) if (x == r) return x->alive;
        return false;
    }

    // Fires the phase-2 lasers whose warning ran out: the buff (if the target
    // is still alive) and a hit on a player standing on the shown line.
    void UpdateRegulusPending(float dt, float playerCX, float playerCY, float& playerHP) {
        bool fired = false;
        for (auto& p : regulusPending) {
            p.left -= dt;
            if (p.left > 0.0f) continue;
            fired = true;
            if (p.mob ? StillHere(p.mob) : (p.ranged && StillHere(p.ranged)))
                ApplyRegulusBuff(p.mob, p.mob ? nullptr : p.ranged, p.buff, p.x1, p.y1, p.bodyRadius);
            regulusBeams.push_back({ p.x0, p.y0, p.x1, p.y1, 0.0f, p.buff });
            if (p.harmless) continue;
            const float ax = p.x1 - p.x0, ay = p.y1 - p.y0;
            const float len2 = ax * ax + ay * ay;
            float u = len2 > 0.001f ? ((playerCX - p.x0) * ax + (playerCY - p.y0) * ay) / len2 : 0.0f;
            u = std::clamp(u, 0.0f, 1.0f);
            const float hx = p.x0 + ax * u - playerCX, hy = p.y0 + ay * u - playerCY;
            if (hx * hx + hy * hy <= Monster::REGULUS_LASER_HIT_RADIUS * Monster::REGULUS_LASER_HIT_RADIUS)
                HurtPlayer(playerHP, Monster::REGULUS_LASER_DAMAGE, "REGULUS_LASER");
        }
        if (fired) Audio::Play(Audio::Cue::EliteRegulusBeam);
        regulusPending.erase(std::remove_if(regulusPending.begin(), regulusPending.end(),
            [](const RegulusPending& p) { return p.left <= 0.0f; }), regulusPending.end());
    }

    // Strike lasers (phase 2: one at the player; phase 3: also one at where
    // the player will be). Warned like the buff lasers, no buff, a hit only.
    void QueueRegulusStrikes(const Monster& source, float playerCX, float playerCY) {
        const int diff = (int)g_Difficulty;
        const int strikes = elite_diff::RegulusStrikes(diff, source.RegulusPhase());
        if (strikes <= 0) return;
        const glm::vec2 from(source.worldX, source.worldY);
        if (!space::Reaches(space::SpaceAt(from.x, from.y), playerCX, playerCY)) return;
        const float warn = elite_diff::RegulusWarn(diff);
        auto queue = [&](glm::vec2 aim, float lineWarn) {
            glm::vec2 d = aim - from;
            const float len = glm::length(d);
            if (len < 1.0f || len > Monster::REGULUS_STRIKE_RANGE) return;
            d /= len;
            const float reach = len + Monster::REGULUS_STRIKE_OVERSHOOT;
            RegulusPending p;
            p.buff = Monster::REGULUS_BUFF_STEALTH;     // the violet line
            p.x0 = from.x; p.y0 = from.y; p.x1 = from.x + d.x * reach; p.y1 = from.y + d.y * reach;
            p.left = p.warn = lineWarn;
            p.harmless = !elite_diff::RegulusLineHurts(diff);
            regulusPending.push_back(p);
        };
        const glm::vec2 player(playerCX, playerCY);
        queue(player, warn);
        if (strikes >= 2) {
            // The lead shot fires a beat after the first, so both can be read.
            const float leadWarn = warn + Monster::REGULUS_LEAD_EXTRA_WARN;
            const glm::vec2 lead = regulusPlayerVel * leadWarn;
            if (glm::length(lead) > 40.0f) queue(player + lead, leadWarn);   // standing still: one line is enough
        }
    }

    void UpdateRegulusShots(float dt, float playerCX, float playerCY, float& playerHP) {
        UpdateRegulusPending(dt, playerCX, playerCY, playerHP);
        const glm::vec2 player(playerCX, playerCY);
        if (regulusHasLastPlayer && dt > 0.0f) {
            const glm::vec2 v = (player - regulusLastPlayer) / dt;
            const float k = std::min(1.0f, dt / 0.15f);
            regulusPlayerVel += (glm::length(v) < 3000.0f ? v - regulusPlayerVel : -regulusPlayerVel) * k;
        }
        regulusLastPlayer = player;
        regulusHasLastPlayer = true;
        constexpr float rangeSq = Monster::REGULUS_SHOT_RANGE *
                                  Monster::REGULUS_SHOT_RANGE;
        struct Cand { Monster* mob; RangedMob* ranged; };
        std::vector<Cand> pool;
        for (auto* source : monsters) {
            if (!source->alive || source->kind != MobKind::REGULUS) continue;
            source->regulusShotTimer -= dt;
            if (source->regulusShotTimer > 0.0f) continue;

            pool.clear();
            // Regulus does not see past a window border, so it never aims
            // a laser into another space.
            const int sourceSpace = space::SpaceAt(source->worldX, source->worldY);
            const auto inRange = [&](float x, float y) {
                const float dx = x - source->worldX, dy = y - source->worldY;
                return dx * dx + dy * dy <= rangeSq && space::Reaches(sourceSpace, x, y);
            };
            for (auto* target : monsters)
                if (RegulusBuffable(*target) && RegulusFree(*target) &&
                    inRange(target->worldX, target->worldY))
                    pool.push_back({ target, nullptr });
            // Ranged mobs only take shields (their movement is not speed-driven).
            for (auto* target : rangedMobs)
                if (target->alive && RegulusEligible(target->regulusShield) &&
                    inRange(target->worldX, target->worldY))
                    pool.push_back({ nullptr, target });

            const int diff = (int)g_Difficulty;
            const float interval = elite_diff::RegulusInterval(diff);
            source->regulusHasTarget = !pool.empty();
            if (pool.empty()) {
                if (elite_diff::RegulusStrikes(diff, source->RegulusPhase()) > 0) {   // no ally to buff: the strikes still come
                    QueueRegulusStrikes(*source, playerCX, playerCY);
                    gamelog::FightPattern("LASER_STRIKE");
                    source->regulusShotTimer = interval;
                    continue;
                }
                source->regulusShotTimer = 0.2f;   // look again shortly
                continue;
            }
            const int shots = std::min((int)pool.size(), elite_diff::RegulusVolley(diff));
            const bool warned = source->RegulusPhase() >= 2;
            if (warned) {
                gamelog::FightPattern("LASER_LINES");
                QueueRegulusStrikes(*source, playerCX, playerCY);
            }
            else Audio::Play(Audio::Cue::EliteRegulusBeam);
            for (int n = 0; n < shots; ++n) {
                const int idx = n + rand() % ((int)pool.size() - n);
                std::swap(pool[n], pool[idx]);
                const Cand c = pool[n];
                float tx, ty, bodyRadius;
                int buff = Monster::REGULUS_BUFF_SHIELD;
                if (c.mob) {
                    tx = c.mob->worldX; ty = c.mob->worldY;
                    bodyRadius = (c.mob->summoned ? 28.0f : 18.0f) * c.mob->sizeScale;
                    buff = rand() % (elite_diff::RegulusStealth(diff) ? 3 : 2);   // EASY: no cloak
                } else {
                    tx = c.ranged->worldX; ty = c.ranged->worldY;
                    bodyRadius = RangedMob::VISUAL_BASE_PX;
                }
                if (warned) {
                    // Reserve the target now so the next volley skips it.
                    if (c.mob) c.mob->regulusReserved = true;
                    else c.ranged->regulusShield.acquiredOnce = true;
                    RegulusPending p;
                    p.mob = c.mob; p.ranged = c.ranged; p.buff = buff;
                    p.x0 = source->worldX; p.y0 = source->worldY; p.x1 = tx; p.y1 = ty;
                    p.left = p.warn = elite_diff::RegulusWarn(diff);
                    p.harmless = !elite_diff::RegulusLineHurts(diff);
                    p.bodyRadius = bodyRadius;
                    regulusPending.push_back(p);
                    continue;
                }
                ApplyRegulusBuff(c.mob, c.ranged, buff, tx, ty, bodyRadius);
                regulusBeams.push_back({ source->worldX, source->worldY, tx, ty, 0.0f, buff });
            }
            source->regulusShotTimer = interval;
        }
    }

    // A wave passing an ally: a shield, or its shield filled up again.
    static bool WaveShield(EnemyShieldState& sh, float hp, float x, float y, float bodyRadius) {
        if (sh.acquiredOnce && sh.maxHp > 0.0f) {
            if (sh.hp >= sh.maxHp) return false;
            sh.hp = sh.maxHp;
        } else {
            sh = {};
            sh.acquiredOnce = true;
            sh.hp = sh.maxHp = std::max(1.0f, hp) * regulus_wave::kShieldShare;
        }
        sh.flashTimer = MOB_HIT_FLASH_TIME;
        sh.grantTimer = SHIELD_GRANT_TIME;
        SpawnRegulusShieldGrantParticles(x, y, bodyRadius);
        return true;
    }

    // Light dust thrown off a running band (g_Sparks).
    static void WaveSparks(const regulus_wave::Wave& w, float r, float dt) {
        const float arc = w.halfArc * 2.0f * r;
        float n = arc / 100.0f * 10.0f * dt;   // about 10 a second per 100 px of band
        for (; n > 0.0f; n -= 1.0f) {
            if ((float)(rand() % 1001) / 1000.0f >= n) continue;
            const float a = w.aim + ((float)(rand() % 2001) / 1000.0f - 1.0f) * w.halfArc;
            if (!regulus_wave::Covers(w, cosf(a), sinf(a))) continue;   // ring lanes, crown gaps
            const float out = 60.0f + (float)(rand() % 120);
            Spark sp;
            sp.x = w.x + cosf(a) * r; sp.y = w.y + sinf(a) * r;
            sp.vx = cosf(a) * out; sp.vy = sinf(a) * out;
            sp.maxLife = sp.life = 0.25f + (float)(rand() % 200) / 1000.0f;
            sp.size = 1.2f + (float)(rand() % 120) / 100.0f;
            glm::vec3 c = REGULUS_SHIELD_COLOR;
            regulus_look::ShiftHue(c.r, c.g, c.b, ((float)(rand() % 1001) / 1000.0f - 0.5f) * 0.4f);
            c = glm::mix(c, glm::vec3(1.0f), 0.3f);
            sp.r = c.r; sp.g = c.g; sp.b = c.b;
            g_Sparks.push_back(sp);
        }
    }

    // Nightmare royal wave (RegulusWave.h): starts fan waves from phase 2 and
    // a ring at each phase change, then runs the bands out.
    void UpdateRegulusWaves(float dt, float playerCX, float playerCY, float& playerHP) {
        namespace rw = regulus_wave;
        const bool on = elite_diff::RegulusWave((int)g_Difficulty);
        for (auto* src : monsters) {
            if (!on || !src->alive || src->kind != MobKind::REGULUS || !src->UsesEliteGates()) continue;
            const int phase = src->RegulusPhase();
            if (src->regulusWavePhase == 0) src->regulusWavePhase = phase;
            if (phase > src->regulusWavePhase) {   // a gate opened: the ring
                src->regulusWavePhase = phase;
                const float gap = (float)(rand() % 628) * 0.01f;
                regulusWaves.push_back(rw::Ring(src->worldX, src->worldY, gap, src));
                src->regulusWaveTimer = rw::kInterval * 0.5f + rw::kRingWarn + rw::kRingTravel;
                continue;
            }
            if (phase < 2) continue;
            src->regulusWaveTimer -= dt;
            if (src->regulusWaveTimer > 0.0f) continue;
            src->regulusWaveTimer = rw::kInterval;
            const float dx = playerCX - src->worldX, dy = playerCY - src->worldY;
            if (dx * dx + dy * dy > (rw::kRadius + 200.0f) * (rw::kRadius + 200.0f)) continue;
            if (!space::Reaches(space::SpaceAt(src->worldX, src->worldY), playerCX, playerCY)) continue;
            regulusWaves.push_back(rw::Fan(src->worldX, src->worldY, playerCX, playerCY, phase, src));
        }
        bool fired = false, shielded = false;
        for (auto& w : regulusWaves) {
            if (w.age < 0.0f) {
                w.warn -= dt;
                // A Regulus killed during the warning takes its wave with it.
                if (!StillHere(static_cast<const Monster*>(w.source))) { w.age = 1.0e9f; continue; }
                if (w.warn > 0.0f) continue;
                w.age = 0.0f;
                fired = true;
                gamelog::FightOverlay(w.ring ? "WAVE_RING" : "WAVE");
                continue;
            }
            const float a0 = w.age, a1 = w.age + dt;
            w.age = a1;
            const int space0 = space::SpaceAt(w.x, w.y);
            for (int b = 0; b < w.bands; ++b) {
                const float r = rw::BandRadius(w, b, a1);
                if (r > 0.0f) WaveSparks(w, r, dt);
                if (!w.hit[b] && space::Reaches(space0, playerCX, playerCY) &&
                    rw::Crossed(w, b, a0, a1, playerCX, playerCY)) {
                    w.hit[b] = true;
                    HurtPlayer(playerHP, rw::kDamage, "REGULUS_WAVE");
                }
                for (auto* m : monsters) {
                    if (!RegulusBuffable(*m) || !space::Reaches(space0, m->worldX, m->worldY)) continue;
                    const float br = (m->summoned ? 28.0f : 18.0f) * m->sizeScale;
                    if (rw::Crossed(w, b, a0, a1, m->worldX, m->worldY, br))
                        shielded = WaveShield(m->regulusShield, m->hp, m->worldX, m->worldY, br) || shielded;
                }
                for (auto* m : rangedMobs) {
                    if (!m->alive || !space::Reaches(space0, m->worldX, m->worldY)) continue;
                    if (rw::Crossed(w, b, a0, a1, m->worldX, m->worldY, RangedMob::VISUAL_BASE_PX))
                        shielded = WaveShield(m->regulusShield, m->hp, m->worldX, m->worldY,
                                              RangedMob::VISUAL_BASE_PX) || shielded;
                }
            }
        }
        if (fired) Audio::Play(Audio::Cue::EliteRegulusBeam);
        if (shielded) Audio::Play(Audio::Cue::EliteRegulusShield);
        regulusWaves.erase(std::remove_if(regulusWaves.begin(), regulusWaves.end(),
            [](const rw::Wave& w) { return w.age >= rw::Life(w); }), regulusWaves.end());
    }

    void UpdateRegulusBeams(float dt) {
        for (auto& beam : regulusBeams) beam.age += dt;
        regulusBeams.erase(std::remove_if(regulusBeams.begin(), regulusBeams.end(),
            [](const RegulusBeam& b) {
                return b.age >= std::max(Monster::REGULUS_BEAM_TIME, regulus_look::kLife);
            }),
            regulusBeams.end());
    }

    // Genesis shell-core cycle (Astral_Enemy_Blueprints_v3 2.3): track the
    // player while the three shells charge, lock the aim at 3/3, throw all
    // three Swarms through the muzzle gap, regroup. Thrown Swarms use their
    // own cap.
    void UpdateGenesisRotorLauncher(Monster& g,float dt,float px,float py,
                                    std::vector<Monster*>& born) {
        g.genesisRotorShotAge+=dt;
        // Current aim follows the player throughout production, including the
        // release frame. Already released units keep their own fixed heading.
        float turn=atan2f(py-g.worldY,px-g.worldX)-g.hiveOrbitAngle;
        while(turn>3.14159265f) turn-=6.2831853f;
        while(turn<-3.14159265f) turn+=6.2831853f;
        g.hiveOrbitAngle+=std::clamp(turn,-9.0f*dt,9.0f*dt);
        const float duration=g.hivePhase==4 ? Monster::GENESIS_ROTOR_PREP :
                             g.hivePhase==5 ? (g.genesisLaneVolley ? Monster::GENESIS_LANE_GAP : Monster::GENESIS_ROTOR_GAP)
                                            : Monster::GENESIS_ROTOR_RECOVER;
        if(g.hivePhase==6) {
            if(g.spawnTimer>=duration) {
                g.hivePhase=0; g.spawnTimer=0; g.hiveSpawnCount=0;
                g.genesisNextRotor=false;
            }
            return;
        }
        if(!g.genesisRotorLoaded && g.spawnTimer>=duration-Monster::GENESIS_ROTOR_FORM) {
            g.genesisRotorLoaded=true; // a shot-down loaded unit is not replaced
            int own=0,total=(int)born.size();
            for(auto* m:monsters) if(m->alive) {
                ++total;
                if(m->genesisFromLauncher && m->thrownOwnerId==g.genesisId) ++own;
            }
            for(auto* m:born) if(m->genesisFromLauncher && m->thrownOwnerId==g.genesisId) ++own;
            if(own<Monster::GENESIS_ROTOR_CAP && total<130) {
                const auto p=g.GenesisRotorFeedPoint(0);
                auto* child=new Monster(p.x,p.y);
                bool scopeCapsule=false;
                MobKind pick=MobKind::ROTOR;
                if(g.genesisRandomSummons) {            // Nightmare: the loaded unit is a random enemy
                    MobKind pool[16];
                    const int n=GenesisSummonPool(pool);
                    const int roll=rand()%(n+1);
                    scopeCapsule=roll==n;
                    if(!scopeCapsule) pick=pool[roll];
                }
                child->MakeKind(pick);
                child->genesisFromLauncher=true;
                if(g.genesisRandomSummons) {
                    child->hp*=g.genesisChildHpMult;
                    child->genesisNaturalScale=scopeCapsule ? 1.0f : child->sizeScale;
                    child->genesisSummoned=!scopeCapsule;
                    if(scopeCapsule) {                  // a Scope loaded in the cradle: bursts into one after landing
                        child->genesisSummonCarrier=true;
                        child->genesisCarryScope=true;
                        child->genesisSummonHpMult=g.genesisChildHpMult;
                    }
                }
                child->genesisRotorFullScale=g.GenesisRotorOutputScale();
                child->sizeScale=Monster::GenesisRotorFormScale(child->genesisRotorFullScale,0);
                child->genesisThrown=true; // reuse summon caps and no-farm rewards
                child->TakeGenesisControl(g.genesisId);
                child->genesisRotorPhase=1;
                born.push_back(child);
            }
        }
        const float u=std::clamp((g.spawnTimer-(duration-Monster::GENESIS_ROTOR_FORM))/
                                 Monster::GENESIS_ROTOR_FORM,0.0f,1.0f);
        bool launched=false;
        auto feed=[&](Monster* child) {
            if(!child->alive || child->thrownOwnerId!=g.genesisId || child->genesisRotorPhase!=1) return;
            const auto p=g.GenesisRotorFeedPoint(u);
            child->worldX=p.x; child->worldY=p.y;
            child->sizeScale=Monster::GenesisRotorFormScale(child->genesisRotorFullScale,u);
            child->thrownTimer=u*Monster::GENESIS_ROTOR_FORM;
            child->thrownSpin=g.hiveOrbitAngle;
            if(g.spawnTimer>=duration) {
                float tx=px,ty=py;
                if(g.genesisLaneVolley) {               // phase 2: its slot in the row
                    const auto& t=g.genesisLaneTargets[std::min(g.hiveSpawnCount,Monster::GENESIS_ROTOR_COUNT-1)];
                    tx=t.x; ty=t.y;
                }
                child->genesisLaneShot=g.genesisLaneVolley;
                child->genesisLaneHit=false;
                child->LaunchGenesisRotor(tx,ty,atan2f(ty-g.worldY,tx-g.worldX)); launched=true;
            }
        };
        for(auto* child:monsters) feed(child);
        for(auto* child:born) feed(child);
        if(g.spawnTimer<duration) return;
        ++g.hiveSpawnCount;
        if(launched) {
            Audio::Play(Audio::Cue::EliteGenesisThrow);
            g.genesisRotorShotAge=0;
            g.genesisRotorRecoilDir=glm::vec2(cosf(g.hiveOrbitAngle),sinf(g.hiveOrbitAngle));
        }
        g.genesisRotorLoaded=false;
        g.spawnTimer=0; // no catch-up burst after a long frame
        g.hivePhase=g.hiveSpawnCount>=Monster::GENESIS_ROTOR_COUNT ? 6 : 5;
    }

    // Every regular enemy a Genesis can summon: the ground kinds that are not elites or the
    // boss, and the Scope (a ranged enemy, its own class). Uniform: each is one entry.
    static int GenesisSummonPool(MobKind* out) {
        int n = 0;
        for (int k = 0; k < (int)MobKind::NORMA && n < 15; ++k) {   // NORMA stays out of the pool
            const MobKind kind = (MobKind)k;
            if (IsEliteMob(kind)) continue;
            out[n++] = kind;
        }
        return n;                                         // the Scope is one more, after these
    }

    // Ground enemies are thrown as themselves. Only a Scope (its own class) is thrown as a
    // capsule that, once landed and stunned, bursts silently into a Scope.
    void OpenGenesisCapsule(Monster& c) {
        const int owner = c.thrownOwnerId;
        {
            auto* r = new RangedMob(c.worldX, c.worldY, spawnScreenW, spawnScreenH);
            r->hp *= c.genesisSummonHpMult;
            r->genesisSummoned = true;
            r->summonOwnerId = owner;
            r->freeColor = r->color;
            r->color = Monster::GENESIS_CONTROLLED_COLOR;
            r->hitFlashTimer = 0.25f;
            rangedMobs.push_back(r);
            c.alive = false; c.scored = true; c.noBlast = true;     // the capsule is spent
            passive_hooks::EnemyRemoved(&c);                         // hatching is not a kill (no chain / kill-burst)
        }
    }

    void UpdateGenesisLaunchers(float dt, float playerCX, float playerCY) {
        std::vector<Monster*> born;
        const int total = (int)monsters.size();
        for (auto* c : monsters)
            if (c->alive && c->genesisSummonCarrier && c->thrownPhase == 0 && c->genesisRotorPhase == 0 && c->genesisControlled)
                OpenGenesisCapsule(*c);

        for (auto* m : monsters) {
            if (m->kind != MobKind::GENESIS) continue;
            if (!m->alive) {
                for(auto* child:monsters) if(child->alive && child->thrownOwnerId==m->genesisId)
                    child->ReleaseGenesisControl();          // the control is cut with its Genesis
                for(auto* r:rangedMobs) if(r->alive && r->summonOwnerId==m->genesisId) {
                    // a summoned Scope keeps its controlled colour too
                    r->summonOwnerId = 0;
                }
                for(auto* child:monsters) if(child->alive && child->thrownOwnerId==m->genesisId && child->genesisRotorPhase>0) {
                    if(child->genesisRotorPhase==1) {
                        child->alive=false; child->scored=true; child->noBlast=true;
                    } else if(child->genesisRotorPhase==2) {
                        child->genesisRotorPhase=3; child->thrownTimer=0;
                        for(auto& p:child->antaresTrail) p=glm::vec3(child->worldX,child->worldY,child->thrownSpin);
                    }
                }
                continue;
            }
            m->hivePulseTimer=std::max(0.0f,m->hivePulseTimer-dt);
            m->genesisRecoil=std::max(0.0f,m->genesisRecoil-dt*4.0f);
            if(m->genesisEntry<Monster::GENESIS_ENTRY_TIME) {   // still assembling: no tracking or charge yet
                m->genesisEntry+=dt;
                continue;
            }
            m->spawnTimer+=dt;
            if(m->hivePhase>=4) {
                UpdateGenesisRotorLauncher(*m,dt,playerCX,playerCY,born);
                continue;
            }
            const float toX = playerCX - m->worldX, toY = playerCY - m->worldY;
            const float toAngle = atan2f(toY, toX);

            if (m->hivePhase == 0) {
                float turn = toAngle - m->hiveOrbitAngle;
                while (turn > 3.14159265f) turn -= 6.28318531f;
                while (turn < -3.14159265f) turn += 6.28318531f;
                const float maxTurn = Monster::GENESIS_TURN_RATE * dt;
                m->hiveOrbitAngle += std::clamp(turn, -maxTurn, maxTurn);
                m->hiveOpenFactor = 0.0f;
                // The next attack owns its waiting animation. Rotor waiting
                // must never fill Swarm slots or perform the Swarm shell spin.
                if(m->genesisNextRotor) {
                    m->genesisShellSpin=0;
                    if(m->spawnTimer>=Monster::GENESIS_ROTOR_WAIT) {
                        Audio::Play(Audio::Cue::EnemyTelegraph);   // Rotor 발사대 준비 예고
                        m->genesisLaneVolley=false;
                        if(m->GenesisPhase()>=2) {
                            m->PlanGenesisLane(playerCX,playerCY);
                            gamelog::FightPattern("ROTOR_LANE");
                        } else {
                            gamelog::FightPattern("ROTOR");
                        }
                        m->hivePhase=4; m->spawnTimer=0; m->hiveSpawnCount=0;
                        m->genesisRotorLoaded=false; m->genesisRotorShotAge=1;
                    }
                    continue;
                }
                // The shell ring makes one full turn per charge, easing in
                // and out, so the muzzle gap stops on the facing at 3/3.
                const float fullTurn = 6.2831853f;
                const float u = std::min(1.0f, m->spawnTimer / Monster::GENESIS_TRACK_TIME);
                m->genesisShellSpin = m->genesisSpinBase + fullTurn * u * u * (3.0f - 2.0f * u);
                if (m->GenesisStacks() >= Monster::GENESIS_STACKS) {
                    m->genesisSpinBase = 0.0f;
                    m->genesisShellSpin = m->genesisSpinBase;
                    // Lock the aim now so the aim lines tell the truth.
                    Audio::Play(Audio::Cue::EliteGenesisAim);
                    gamelog::FightPattern(m->GenesisPhase() >= 3 ? "THROW_MARK" : "THROW");
                    m->hivePhase = 1;
                    m->spawnTimer = 0.0f;
                    m->hiveSpawnCount = 0;
                    m->genesisNextRotor = true;
                    m->genesisAimAngle = m->hiveOrbitAngle;
                    // Landing points, rolled once so the aim lines show
                    // exactly where each Swarm will go: the first on the
                    // player, the rest uniform over a disc around them.
                    for (int i = 0; i < 3; ++i) {
                        const float ur = (float)(rand() % 1001) / 1000.0f;
                        const float ua = (float)(rand() % 1001) / 1000.0f;
                        const float r = i == 0 ? 0.0f
                            : Monster::GENESIS_SCATTER_RADIUS * std::sqrt(ur);
                        const float a = ua * 6.2831853f;
                        m->genesisShotX[i] = playerCX + cosf(a) * r;
                        m->genesisShotY[i] = playerCY + sinf(a) * r;
                    }
                }
            } else if (m->hivePhase == 1) {
                m->hiveOpenFactor = std::min(1.0f, m->spawnTimer / Monster::GENESIS_AIM_TIME);
                if (m->spawnTimer >= Monster::GENESIS_AIM_TIME) {
                    m->hivePhase = 2;
                    // First Swarm is fed into the core, then thrown.
                    m->spawnTimer = Monster::GENESIS_THROW_GAP - Monster::GENESIS_FEED_TIME;
                }
            } else if (m->hivePhase == 2) {
                m->hiveOpenFactor = 1.0f;
                if (m->hiveSpawnCount < Monster::GENESIS_STACKS &&
                    m->spawnTimer >= Monster::GENESIS_THROW_GAP) {
                    m->spawnTimer = 0.0f;
                    int ownAlive = 0;
                    for (auto* s : monsters)
                        if (s->alive && s->genesisThrown && !s->genesisFromLauncher &&
                            s->thrownOwnerId == m->genesisId)
                            ++ownAlive;
                    for (auto* s : born)
                        if (!s->genesisFromLauncher && s->thrownOwnerId == m->genesisId) ++ownAlive;
                    for (auto* r : rangedMobs)
                        if (r->alive && r->summonOwnerId == m->genesisId) ++ownAlive;
                    if (ownAlive < Monster::GENESIS_THROWN_CAP &&
                        total + (int)born.size() < 130) {
                        const int shot = std::min(m->hiveSpawnCount, 2);
                        const float hullR = 18.0f * m->sizeScale * 2.05f;
                        const float mx = m->worldX + cosf(m->genesisAimAngle) * hullR * 0.9f;
                        const float my = m->worldY + sinf(m->genesisAimAngle) * hullR * 0.9f;
                        Monster* child = new Monster(mx, my, 1.0f);
                        bool scopeCapsule = false;
                        if (m->genesisRandomSummons) {              // Nightmare: the unit is a random enemy from the throw on
                            MobKind pool[16];
                            const int n = GenesisSummonPool(pool);
                            const int roll = rand() % (n + 1);
                            scopeCapsule = roll == n;
                            child->MakeKind(scopeCapsule ? MobKind::SWARM : pool[roll]);
                            child->genesisSummoned = !scopeCapsule;
                        } else {
                            child->MakeKind(MobKind::SWARM);
                        }
                        child->hp *= m->genesisChildHpMult;
                        child->BeginThrownFlight(m->genesisShotX[shot],
                                                 m->genesisShotY[shot]);
                        if (m->GenesisPhase() >= 3)          // phase 3: a ring stays where it lands
                            m->AddGenesisMark(shot, m->genesisShotX[shot], m->genesisShotY[shot],
                                              child->thrownDuration);
                        child->TakeGenesisControl(m->genesisId);
                        if (scopeCapsule) {
                            child->genesisSummonCarrier = true;
                            child->genesisCarryScope = true;
                            child->genesisSummonHpMult = m->genesisChildHpMult;
                        }
                        born.push_back(child);
                        Audio::Play(Audio::Cue::EliteGenesisThrow);
                    }
                    ++m->hiveSpawnCount;
                    m->hivePulseTimer = 0.22f;
                    m->genesisRecoil = 1.0f;
                }
                if (m->hiveSpawnCount >= Monster::GENESIS_STACKS &&
                    m->spawnTimer >= Monster::GENESIS_THROW_END) {
                    // Shells are empty: regroup, then charge the next volley.
                    m->hivePhase = 3;
                    m->spawnTimer = 0.0f;
                }
            } else {
                m->hiveOpenFactor = std::max(0.0f, 1.0f - m->spawnTimer /
                                                   Monster::GENESIS_RECOVER_TIME);
                if (m->spawnTimer >= Monster::GENESIS_RECOVER_TIME) {
                    m->hivePhase = 0;
                    m->spawnTimer = 0.0f;
                    m->hiveSpawnCount = 0;
                }
            }
        }
        for (auto* child : born) monsters.push_back(child);
    }

    // A finished craft leaves through the door a Lynx has open. Craft whose
    // Lynx has gone burst at once.
    // Position separation only; crowding never damages anyone.
    void ResolveMonsterCrowding(float /*dt*/) {
        constexpr float kNormalGap = 24.0f;
        constexpr float kSummonedGap = 32.0f;
        for (size_t i = 0; i < monsters.size(); ++i) {
            // Thrown Swarms in flight pass through other enemies.
            if (!monsters[i]->alive || monsters[i]->trainingDummy || monsters[i]->thrownPhase == 1 || monsters[i]->genesisRotorPhase > 0) continue;
            const int tierI = CollisionTier(monsters[i]);
            const float radiusI = monsters[i]->summoned ? kSummonedGap : kNormalGap;
            for (size_t j = i + 1; j < monsters.size(); ++j) {
                if (!monsters[j]->alive || monsters[j]->trainingDummy || monsters[j]->thrownPhase == 1 || monsters[j]->genesisRotorPhase > 0) continue;
                float dx = monsters[j]->worldX - monsters[i]->worldX;
                float dy = monsters[j]->worldY - monsters[i]->worldY;
                const float distanceSq = dx * dx + dy * dy;
                const float radiusJ = monsters[j]->summoned ? kSummonedGap : kNormalGap;
                const float minDistance = (radiusI + radiusJ) * 0.5f;
                if (distanceSq >= minDistance * minDistance) continue;
                float distance = std::sqrt(distanceSq);
                if (distance <= 0.0001f) {
                    dx = ((i + j) & 1) ? 1.0f : -1.0f;
                    dy = 0.0f;
                    distance = 1.0f;
                }
                const float overlap = minDistance - distance;
                const float nx = dx / distance;
                const float ny = dy / distance;
                const int tierJ = CollisionTier(monsters[j]);
                if (tierI > tierJ) {
                    monsters[j]->worldX += nx * overlap;
                    monsters[j]->worldY += ny * overlap;
                } else if (tierI < tierJ) {
                    monsters[i]->worldX -= nx * overlap;
                    monsters[i]->worldY -= ny * overlap;
                } else {
                    const float half = overlap * 0.5f;
                    monsters[i]->worldX -= nx * half;
                    monsters[i]->worldY -= ny * half;
                    monsters[j]->worldX += nx * half;
                    monsters[j]->worldY += ny * half;
                }
            }
        }
    }
};
