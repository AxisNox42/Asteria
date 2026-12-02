#pragma once
#include <algorithm>
#include <cstdint>
#include <glm/glm.hpp>
#include <cmath>

// Behaviour flags of a shot fired by a synergy card (Bullet::synFlags).
namespace synf {
inline constexpr uint32_t Mark = 1u << 0, Burn = 1u << 1, Grow = 1u << 2, Hover = 1u << 3,
    Return = 1u << 4, Returning = 1u << 5, Trail = 1u << 6, Gravity = 1u << 7,
    Eternal = 1u << 8,   // look only: a 영겁의 반사탄 shot that has bounced (rings by synBounces)
    Absorb = 1u << 9, Erase = 1u << 10, Lob = 1u << 11, Mine = 1u << 12, Orbit = 1u << 13,
    Seek = 1u << 14, Slowed = 1u << 15, Hovering = 1u << 16, Hovered = 1u << 17,
    // Look only (EntityDraw.cpp drawBullet): the frame card that shaped the shot,
    // a mythic echo of an earlier volley, a mythic halo orbiter.
    FrameSniper = 1u << 18, FrameCrossbow = 1u << 19, FrameWave = 1u << 20,
    Echo = 1u << 21, Halo = 1u << 22,
    // 레이저 (LaserFx.h): a laser shot, and the still segment of a beam it turns into
    // (lies from prev to x, hits what is on it, does not move).
    FrameLaser = 1u << 23, Hitscan = 1u << 24,
    LaserBlast = 1u << 25,   // 과부하 레이저's released beam: wider than the shot size cap
    CritEchoShot = 1u << 26, // 치명 반응's extra shot: its own crits set off no further echo
    Grazed = 1u << 27,       // an enemy shot already counted by 스침 (T_GRAZE); Bullet::grazed is Graze Recovery's
    GrazeNear = 1u << 28,    // an enemy shot inside the 스침 band, counted once it leaves without hitting
    Clone = 1u << 29,        // a 분신 사격 copy of the ship's shot: a laser copy is its own flash beam, never the main beam
    FrameShotgun = 1u << 30; // look only: a 샷건 pellet, drawn as a tracer streak
}
inline constexpr uint32_t kSynNoHit = synf::Lob | synf::Mine;   // a shell or a mine does not hit on the way

class Bullet {
public:
    float x, y;
    float dirX, dirY;
    float speed = 1200.0f;
    bool active = true;
    bool isEnemy = false;

    // 유도탄 — 적 탄환은 플레이어 쪽, 플레이어 탄환은 가장 가까운 적 쪽으로 방향 보정
    bool  homing       = false;
    float homingTurn   = 5.0f;   // 라디안/초
    float homingTurnStart = 0.0f; // 0이면 homingTurn을 고정값으로 사용
    float homingTurnRampStart = 0.0f;
    float homingDuration = 0.0f; // 0이면 기존처럼 수명 제한 없이 유도
    float homingElapsed  = 0.0f;
    // 플레이어 총탄의 조준 유도 (추적 유도탄·끈질긴 사냥탄, ProjectileSystem.cpp): 쏜 순간의 커서 자리
    // (homingAnchorX/Y) 에서 kHomingLockRadius 안의 가장 가까운 적을 homingLock 으로 잠그고 그 적만 쫓는다.
    // 잠근 적이 죽거나 (관통탄이) 맞히고 지나가면 같은 자리 근처의 다음 적, 없으면 직진.
    // homingAnchored 가 false 인 유도탄(스킬 파편·분열 탄 등)은 탄에서 가장 가까운 적을 쫓는다.
    bool  homingAnchored = false;
    float homingAnchorX = 0.0f, homingAnchorY = 0.0f;
    const void* homingLock = nullptr;   // 비교만 한다 (죽은 적을 역참조하지 않음)
    // 한 번에 여러 발(산개탄·샷건 등)이 같은 적을 쫓을 때 한 줄로 겹치지 않게: 발사 때 커서 거리에서의
    // 옆 간격(px, 부호 = 방향). 표적 옆으로 이만큼 비켜 조준하다가 표적에 가까워질수록 0으로 줄어 모인다.
    float homingSide = 0.0f;
    float homingSideDist = 1.0f;   // 그 간격을 잰 거리(쏜 순간 커서까지): 남은 거리 비율의 제곱만큼 간격이 줄어든다
    // 개별 데미지 배율
    float dmgMult      = 1.0f;
    // 적 탄환과 충돌해도 유지되는 관통 잔량
    float pierceRemaining = 0.0f;
    // 사거리 제한 발사체. 0이면 무제한.
    float maxRange  = 0.0f;
    float traveled  = 0.0f;
    // 렌더 크기 배율
    float sizeScale = 1.0f;
    // 적 총알 데미지 (>0 이면 플레이어 피격 시 이 값. 0 = 기본 10). 반사 총알용.
    float enemyDmg = 0.0f;
    // 플레이어 탄으로 지울 수 있는 적 탄환. 일부 보스 패턴 전용.
    bool  shootableEnemy = false;
    float shootableHp    = 1.0f;
    // 직전 프레임 위치 — 스윕(레이캐스트) 충돌 판정용
    float prevX = 0.0f, prevY = 0.0f;
    // 발사 가속(SAM 미사일 느낌) — launchRamp<1 이면 느리게 출발해 점점 빨라짐.
    //   launchAccel(초당 증가)이 0 이면 비활성(기존 동작). launchRamp 1.0 으로 수렴.
    float launchRamp  = 1.0f;
    float launchAccel = 0.0f;
    // Passive augments: a piercing shot keeps flying after a hit, a blast
    // shot explodes where it lands, and a grazed enemy shot paid its graze.
    bool  piercing   = false;
    bool  blastOnHit = false;
    bool  grazed     = false;
    // Active-skill shot: skill damage multipliers instead of the gun's, no
    // gun procs. skillTag says which skill (ActiveSkills.cpp).
    bool  skillShot  = false;
    bool  forceCrit  = false;
    int   skillTag   = 0;
    // Meteor Lance flight (ActiveSkills.cpp StepSkillBullets): 0 = cruise,
    // 1 = the stall after 200 px, 2 = the burst. lanceTimer = seconds in the phase.
    int   lancePhase = 0;
    float lanceTimer = 0.0f;
    // Gun verbs (Docs/Design/Augment_Synergy_Redesign.md, 동사): a shot
    // that survives pierceLeft hits, turns back at the arena edge bouncesLeft
    // times, splits into splitCount children on its first hit, and bursts for
    // blastPct of the attack where it lands. Children inherit the rest.
    int   pierceLeft   = 0;
    int   bouncesLeft  = 0;
    int   splitCount   = 0;
    float splitDmg     = 0.4f;
    float blastPct     = 0.0f;
    mutable bool splitSpent = false;   // set by the hit hook (it only sees a const shot)
    // Synergy cards (SynergyRuntime.cpp): behaviour flags and the little state they need.
    uint32_t synFlags = 0;
    // Each flag keeps its own state: Grow, Hover, Trail and Orbit can sit on the same shot,
    // and a shared field let Hover's stored speed become Grow's base size.
    float synGrowBase  = 0.0f;         // Grow: sizeScale when fired
    float synTrailAt   = 0.0f;         // Trail: distance of the last dropped zone
    int   synTrailChain = 0;           // Trail: which ribbon its zones join (0 = none dropped yet)
    float synHoverSpeed = 0.0f;        // Hover: speed to restore after the stop
    float synHoverLeft = 0.0f;         // Hover: seconds of stop left
    float synOrbitAngle = 0.0f;        // Orbit: angle around the player
    float synOrbitLeft = 0.0f;         // Orbit: seconds left
    float synTx = 0.0f, synTy = 0.0f;  // a fixed point: where a mortar shell lands, where a mine sits
    float synLandDist = 0.0f;          // distance from the muzzle at which a shell lands / a mine sits (fixed at fire time)
    int   synBounces = 0;              // arena-edge bounces so far
    int   synRicochet = 0;             // enemy-to-enemy bounces left
    int   synPierced = 0;              // enemies passed so far
    // 저격총 위력 관통 (CollisionSystem.h SniperFliesOn): pierceLeft passes cost nothing; after them a
    // kill lets the shot fly on with what the kill did not use. powerLeft = share of its first-hit
    // power still carried (every hit deals that share); powerCrit = the first hit's crit, kept for
    // the later hits (-1 = not hit yet).
    bool  powerPierce = false;
    float powerLeft   = 1.0f;
    int   powerCrit   = -1;
    int   hitscanLeft = 0;             // Hitscan: steps it keeps hitting (one enemy per step)
    bool  mobTick = false;             // Hitscan of the standing laser: each enemy takes it on its own timer (LaserFx MobReady)
    float synBoost = 1.0f;             // the volley's one-shot bonuses folded into dmgMult (still, beat, absorb, dash)
    // Targets a piercing shot already hit, so it hits each one once.
    static constexpr int kHitMemory = 24;   // a laser release hits up to 23 enemies once each
    const void* recentHits[kHitMemory] = {};
    int recentHitNext = 0;
    bool HasHit(const void* target) const {
        for (const void* hit : recentHits)
            if (hit == target) return true;
        return false;
    }
    void ClearHits() {
        for (const void*& hit : recentHits) hit = nullptr;
        recentHitNext = 0;
    }
    // Called when a hit lands: true if the shot flies on (and remembers the
    // target), false if it ends here.
    bool SurvivesHit() {
        if (piercing) return true;
        if (pierceLeft > 0) { --pierceLeft; return true; }
        return false;
    }
    // Turns the shot back at the edge of the arena rectangle; true if it did.
    bool BounceInRect(float minX, float maxX, float minY, float maxY) {
        if (bouncesLeft <= 0) return false;
        bool bounced = false;
        if (x < minX)      { x = minX + (minX - x); dirX = std::fabs(dirX);  bounced = true; }
        else if (x > maxX) { x = maxX - (x - maxX); dirX = -std::fabs(dirX); bounced = true; }
        if (y < minY)      { y = minY + (minY - y); dirY = std::fabs(dirY);  bounced = true; }
        else if (y > maxY) { y = maxY - (y - maxY); dirY = -std::fabs(dirY); bounced = true; }
        if (bounced) {
            x = std::min(std::max(x, minX), maxX);   // a long step must not carry it out the other side
            y = std::min(std::max(y, minY), maxY);
            --bouncesLeft; ClearHits(); prevX = x; prevY = y;
        }
        return bounced;
    }
    void RememberHit(const void* target) {
        recentHits[recentHitNext] = target;
        recentHitNext = (recentHitNext + 1) % kHitMemory;
    }
    // Magnetar whose broken ward face this shot already passed through.
    const void* wardPassed = nullptr;
    bool  crescentBlade = false; // 초승달 검기 — arc 모양 렌더
    // NORMA window space the shot was fired in (SpaceRules.h); -1 until its
    // first update. It dissolves on reaching any other space.
    int   space = -1;
    // space::g_Clock when the shot was first updated; panes opened later do not stop it.
    float firedAt = 0.0f;
    // NORMA's shot: a small square with a short tail (placeholder look).
    bool  normaShot = false;
    // Stopped by every pane it flies into, even one opened after it was fired
    // (a blown pane's burst meeting the panes Detonate reopens).
    bool  anyPaneStops = false;

    glm::vec3 color = glm::vec3(1.0f, 1.0f, 0.0f);

    Bullet(float startX, float startY, float targetX, float targetY) {
        x = startX; y = startY;
        prevX = startX; prevY = startY;
        float dx = targetX - startX;
        float dy = targetY - startY;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > 0.0f) { dirX = dx / dist; dirY = dy / dist; }
        else              { dirX = 0.0f;      dirY = -1.0f;     }
    }

    void Update(float dt) {
        if (synFlags & synf::Hitscan) {   // a beam segment stays where it lies
            if (--hitscanLeft <= 0) active = false;
            return;
        }
        prevX = x;  prevY = y;          // 이동 전 위치 저장 (스윕 판정)
        if (launchAccel > 0.0f && launchRamp < 1.0f) {   // SAM 미사일식 발사 가속
            launchRamp += launchAccel * dt;
            if (launchRamp > 1.0f) launchRamp = 1.0f;
        }
        float step = speed * launchRamp * dt;
        x += dirX * step;
        y += dirY * step;
        traveled += step;   // distance flown (growing, hovering and returning shots read it)
        if (maxRange > 0.0f && traveled > maxRange) active = false;
    }
};

// 저격총 위력 관통 (Docs/Plans/2026-11-24_석궁_저격총_개편_기획.docx): after a sniper shot's hit,
// does it fly on? The fixed pierce cards' passes (pierceLeft, or a shot that pierces everything)
// come first and cost nothing. After them only a kill made by this very hit lets it on (an execute
// is not the shot's kill), carrying what the kill did not use: `dealt / hitDamage` of this hit went
// into the enemy (its shield included). Under kSniperPowerFloor of its first power it ends.
inline constexpr float kSniperPowerFloor = 0.10f;
inline bool SniperFliesOn(Bullet& b, float hitDamage, float dealt, bool shotKilled) {
    if (b.piercing || b.pierceLeft > 0) return b.SurvivesHit();
    if (!shotKilled || !(hitDamage > 0.0f)) return false;
    const float used = std::clamp(dealt / hitDamage, 0.0f, 1.0f);
    b.powerLeft *= 1.0f - used;
    return b.powerLeft >= kSniperPowerFloor;
}

// 조준 유도탄이 잠그는 범위: 쏜 순간의 커서 자리에서 3○ (Bullet::homingAnchored).
inline constexpr float kHomingLockRadius = 240.0f;

// Locks `bullet` onto the living enemy nearest its anchor within kHomingLockRadius
// (a piercing shot skips the ones it already hit). Writes the enemy's position;
// false (and no lock) if none is in range. `avoid` (avoidN entries): enemies other
// shots of the same volley already took; one of them is picked only when nothing
// else is in range. A template so Bullet.h needs no MonsterManager include
// (pass g_MonsterManager).
template <class Monsters>
inline bool LockHomingTarget(const Monsters& monsters, Bullet& bullet,
                             float& targetX, float& targetY,
                             const void* const* avoid = nullptr, int avoidN = 0) {
    const bool pierces = bullet.piercing || bullet.pierceLeft > 0 || bullet.powerPierce;
    const float r2 = kHomingLockRadius * kHomingLockRadius;
    float best = r2, bestTaken = r2;
    const void* pick = nullptr;
    const void* pickTaken = nullptr;
    float takenX = 0.0f, takenY = 0.0f;
    auto consider = [&](const void* id, float ex, float ey) {
        if (pierces && bullet.HasHit(id)) return;
        const float dx = ex - bullet.homingAnchorX, dy = ey - bullet.homingAnchorY;
        const float d = dx * dx + dy * dy;
        bool taken = false;
        for (int i = 0; i < avoidN; ++i) if (avoid[i] == id) { taken = true; break; }
        if (taken) { if (d <= bestTaken) { bestTaken = d; pickTaken = id; takenX = ex; takenY = ey; } }
        else if (d <= best) { best = d; pick = id; targetX = ex; targetY = ey; }
    };
    for (const auto* m : monsters.monsters) if (m->alive) consider(m, m->worldX, m->worldY);
    for (const auto* r : monsters.rangedMobs) if (r->alive) consider(r, r->worldX, r->worldY);
    if (!pick && pickTaken) { pick = pickTaken; targetX = takenX; targetY = takenY; }
    bullet.homingLock = pick;
    return pick != nullptr;
}

// Upper limit of a player shot's sizeScale. Size boosts (warhead, sniper,
// crossbow, growth, ...) multiply together; without a cap a stack covers the
// screen. Skill shots and enemy bullets keep their own sizes.
inline constexpr float kPlayerBulletMaxSizeScale = 4.0f;

inline void ClampPlayerBulletSize(Bullet& bullet) {
    // Laser shots and beams have their own cap (LaserFx.h kMaxLaserScale): the tiers widen them past this one.
    if (bullet.isEnemy || bullet.skillShot ||
        (bullet.synFlags & (synf::LaserBlast | synf::FrameLaser | synf::Hitscan))) return;
    if (bullet.sizeScale > kPlayerBulletMaxSizeScale) bullet.sizeScale = kPlayerBulletMaxSizeScale;
}

// The size a shot is drawn at: capped even if it is drawn before any step clamped it
// (a shot pushed after the projectile step would otherwise flash huge for one frame).
inline float BulletDrawScale(const Bullet& bullet) {
    if (bullet.isEnemy || bullet.skillShot) return bullet.sizeScale;
    return std::min(bullet.sizeScale, kPlayerBulletMaxSizeScale);
}

// 1 for most of a range-limited shot's flight, falling to 0 over its last stretch.
// A shot that grew on the way (거리 성장탄 + 산탄/레이저/근접 탄두) used to pop
// out at full size the frame it reached maxRange; drawn with this it dwindles out.
inline float BulletRangeFade(const Bullet& bullet) {
    if (bullet.maxRange <= 0.0f) return 1.0f;
    const float window = std::min(160.0f, bullet.maxRange * 0.25f);
    if (window <= 0.0f) return 1.0f;
    const float left = bullet.maxRange - bullet.traveled;
    return std::max(0.0f, std::min(1.0f, left / window));
}

struct BulletHaloStyle {
    float innerRadius;
    float innerAlpha;
    float outerRadius;
    float outerAlpha;
};

inline BulletHaloStyle GetBulletHaloStyle(const Bullet& bullet) {
    const float fade = BulletRangeFade(bullet);
    const float r = 4.8f * BulletDrawScale(bullet) * (0.45f + 0.55f * fade);
    float innerRadius = r * 3.1f;
    float innerAlpha = 0.20f * fade;
    if (bullet.crescentBlade) {
        const float grow = std::min(3.8f, 1.0f + bullet.traveled / 160.0f);
        innerRadius = r * 4.0f * grow + 20.0f;
        innerAlpha = 0.10f;
    }
    return { innerRadius, innerAlpha, innerRadius * 2.0f, innerAlpha * 0.35f };
}
