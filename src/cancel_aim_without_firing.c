#include "global.h"
#include "modding.h"
#include "recompconfig.h"
#include "recomputils.h"

// Requests starting or using the held item this frame.
extern s32 sPlayerUseHeldItem;
// Per-frame held-item button flag.
extern s32 sPlayerHeldItemButtonIsHeldDown;
// Input currently used by the player update.
extern Input *sPlayerControlInput;
// Button masks indexed by EquipSlot: B, C-left, C-down, C-right.
extern u16 sPlayerItemButtons[];

// Convert an inventory item ID to the player's item-action ID.
extern PlayerItemAction Player_ItemToItemAction(Player *this, ItemId item);
// Includes both actor lock-on and parallel targeting.
extern bool Player_IsZTargeting(Player *this);
// Switch upper-body actions and reset action progress and blending.
extern void Player_SetUpperAction(PlayState *play, Player *this,
                                  PlayerUpperActionFunc upperActionFunc);
// Item held, not readied.
extern s32 Player_UpperAction_6(Player *this, PlayState *play);
// Readying a shot, releasing the shot once player lets go of the button
extern s32 Player_UpperAction_7(Player *this, PlayState *play);
// Equipped/post-shot state, player can ready another hot
extern s32 Player_UpperAction_8(Player *this, PlayState *play);
// Finishes the shot-ending animation, then enters 6.
extern s32 Player_UpperAction_9(Player *this, PlayState *play);
// Choose the idle animation appropriate to the player's current form/equipment.
extern PlayerAnimationHeader *Player_GetIdleAnim(Player *this);
// Deku upper-body animation used when ending aim.
extern PlayerAnimationHeader gPlayerAnim_pn_tamahakidf;
// Bow draw-ending animation.
extern PlayerAnimationHeader gPlayerAnim_link_bow_bow_shoot_end;

// Keep the magic cost tied to the bubble that incurred it.
static Actor *sBubbleMagicProjectile;
static s32 sBubbleMagicSpent;
// Capture meter state across Magic_Update's entry and return hooks.
static Actor *sMagicUpdateBubble;
static s32 sMagicBeforeUpdate;

static void Player_CancelFirstPersonShot(Player *this, PlayState *play) {
  if ((recomp_get_config_u32("cancel_aim") == 1)) {
    return;
  }
  Actor *projectile;
  bool isHookshot = Player_IsHoldingHookshot(this);
  bool isBow = (this->heldItemAction >= PLAYER_IA_BOW) &&
               (this->heldItemAction <= PLAYER_IA_BOW_LIGHT);
  bool isBubble = (this->transformation == PLAYER_FORM_DEKU) &&
                  (this->heldItemAction == PLAYER_IA_DEKU_NUT);

  if (!CHECK_BTN_ALL(sPlayerControlInput->press.button, BTN_A) ||
      (!isBow && !isHookshot && !isBubble)) {
    return;
  }

  projectile = this->heldActor;
  // Keep the hookshot attached so it remains usable
  if (!isHookshot && (projectile != NULL) &&
      (projectile->id == ACTOR_EN_ARROW) &&
      (projectile->parent == &this->actor)) {
    // Kill before detaching
    Actor_Kill(projectile);
    if (this->actor.child == projectile) {
      this->actor.child = NULL;
    }
    if (this->interactRangeActor == projectile) {
      this->interactRangeActor = NULL;
    }
    this->heldActor = NULL;
    projectile->parent = NULL;

    if (isBubble) {
      if ((sBubbleMagicProjectile == projectile) &&
          (recomp_get_config_u32("refund_bubble_magic") == 0)) {
        // Add the cost back without undoing pickups or exceeding capacity.
        gSaveContext.save.saveInfo.playerData.magic =
            MIN(gSaveContext.save.saveInfo.playerData.magic + sBubbleMagicSpent,
                gSaveContext.magicCapacity);
      }
      if (sBubbleMagicProjectile == projectile) {
        sBubbleMagicProjectile = NULL;
        sBubbleMagicSpent = 0;
      }
      // Since the bubble is killed, magic never gets reset, so it needs to be
      // reset manually
      Magic_Reset(play);
    }
  }

  // Return to a state not ready to fire
  this->unk_B28 = -ABS_ALT(
      this->unk_B28);  // Mark the item unready by turning unk_B28 negative
  this->unk_ACC = 0;   // Reset the upper-action timer
  this->stateFlags3 &=
      ~PLAYER_STATE3_40;  // Clear the marker set when readying a shot
  sPlayerUseHeldItem = false;
  if (isHookshot) {
    Player_SetUpperAction(play, this, Player_UpperAction_6);
    PlayerAnimation_PlayLoop(play, &this->skelAnimeUpper,
                             Player_GetIdleAnim(this));
  } else {
    Player_SetUpperAction(play, this, Player_UpperAction_9);
    PlayerAnimation_PlayOnce(play, &this->skelAnimeUpper,
                             isBubble ? &gPlayerAnim_pn_tamahakidf
                                      : &gPlayerAnim_link_bow_bow_shoot_end);
  }
}

static void Player_RestoreHeldShotButton(Player *this, PlayState *play) {
  if (sPlayerHeldItemButtonIsHeldDown) {
    return;
  }

  // A new item press can skip the game's held button check, so check if the
  // button is still held down or not
  for (EquipSlot slot = EQUIP_SLOT_B; slot <= EQUIP_SLOT_C_RIGHT; slot++) {
    if (CHECK_BTN_ALL(sPlayerControlInput->cur.button,
                      sPlayerItemButtons[slot])) {
      ItemId item = Player_GetItemOnButton(play, this, slot);

      // If item button still held down, don't release shot
      if ((item < ITEM_FD) &&
          (Player_ItemToItemAction(this, item) == this->heldItemAction)) {
        sPlayerHeldItemButtonIsHeldDown = true;
        return;
      }
    }
  }
}

static Player *sUpdatingItemsPlayer;
static PlayState *sUpdatingItemsPlay;
static bool sUpdatingItemsStartedBubbleAim;
static EquipSlot sUpdatingItemsHeldItemButton;

RECOMP_HOOK("Player_UpdateItems")
void hook_Player_UpdateItems(Player *this, PlayState *play) {
  // Save arguments before the original function changes them.
  sUpdatingItemsPlayer = this;
  sUpdatingItemsPlay = play;
  sUpdatingItemsHeldItemButton = this->heldItemButton;
  sUpdatingItemsStartedBubbleAim =
      (this->unk_AA5 == PLAYER_UNKAA5_3) &&
      (this->transformation == PLAYER_FORM_DEKU) &&
      (this->heldItemAction == PLAYER_IA_DEKU_NUT) &&
      (this->itemAction == this->heldItemAction) && !Player_IsZTargeting(this);
}

RECOMP_HOOK_RETURN("Player_UpdateItems")
void hook_return_Player_UpdateItems(void) {
  Player *this = sUpdatingItemsPlayer;
  PlayState *play = sUpdatingItemsPlay;
  bool startedBubbleAim = sUpdatingItemsStartedBubbleAim;
  EquipSlot heldItemButton = sUpdatingItemsHeldItemButton;
  bool maskFixEnabled = false;

  sUpdatingItemsPlayer = NULL;
  sUpdatingItemsPlay = NULL;
  sUpdatingItemsStartedBubbleAim = false;
  if ((this == NULL) || (play == NULL)) {
    return;
  }

  if (this->transformation == PLAYER_FORM_DEKU) {
    maskFixEnabled = (recomp_get_config_u32("deku_mask_fix") == 0);
  } else {
    maskFixEnabled = (recomp_get_config_u32("mask_shot_fix") == 0);
  }

  // Ignore non-trasformation mask toggles while aiming a bubble
  if (maskFixEnabled && startedBubbleAim &&
      (this->unk_AA5 == PLAYER_UNKAA5_5) &&
      (this->itemAction >= PLAYER_IA_MASK_MIN) &&
      (this->itemAction < PLAYER_IA_MASK_GIANT)) {
    this->unk_AA5 = PLAYER_UNKAA5_3;  // Keep first-person aiming active
    this->itemAction = this->heldItemAction;
    this->heldItemButton = heldItemButton;  // Restore the original item button
  }

  // Limit the fixes to first-person shooting (no Z target)
  if ((sPlayerControlInput == NULL) || (this->unk_AA5 != PLAYER_UNKAA5_3) ||
      Player_IsZTargeting(this) ||
      ((this->upperActionFunc != Player_UpperAction_7) &&
       (this->upperActionFunc != Player_UpperAction_8))) {
    return;
  }

  // Handle canceling before upper action runs
  if (maskFixEnabled && (this->upperActionFunc == Player_UpperAction_7)) {
    Player_RestoreHeldShotButton(this, play);
  }
  Player_CancelFirstPersonShot(this, play);
}

RECOMP_HOOK("Magic_Update")
void hook_Magic_Update(PlayState *play) {
  Player *player;
  Actor *bubble;

  sMagicUpdateBubble = NULL;
  // Only the consumption state can debit a charging bubble's magic.
  if (gSaveContext.magicState != MAGIC_STATE_CONSUME) {
    return;
  }

  player = GET_PLAYER(play);
  bubble = player->heldActor;
  if ((player->transformation == PLAYER_FORM_DEKU) &&
      (player->heldItemAction == PLAYER_IA_DEKU_NUT) && (bubble != NULL) &&
      (bubble->id == ACTOR_EN_ARROW) && (bubble->parent == &player->actor)) {
    sMagicUpdateBubble = bubble;
    sMagicBeforeUpdate = gSaveContext.save.saveInfo.playerData.magic;
  }
}

RECOMP_HOOK_RETURN("Magic_Update")
void hook_return_Magic_Update(void) {
  if (sMagicUpdateBubble != NULL) {
    s32 spent = sMagicBeforeUpdate - gSaveContext.save.saveInfo.playerData.magic;

    // Unlimited-magic effects produce no debit and therefore no refund.
    if (spent > 0) {
      sBubbleMagicProjectile = sMagicUpdateBubble;
      sBubbleMagicSpent = spent;
    }
    sMagicUpdateBubble = NULL;
  }
}

RECOMP_HOOK("EnArrow_Destroy")
void hook_EnArrow_Destroy(Actor *projectile, PlayState *play) {
  // A fired or expired bubble must not leave credit for a reused actor address.
  if (sBubbleMagicProjectile == projectile) {
    sBubbleMagicProjectile = NULL;
    sBubbleMagicSpent = 0;
  }
}
