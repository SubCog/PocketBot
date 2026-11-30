#include "g_local.h"
#include "pb_skill.h"
#include "bot_procs.h"

static cvar_t	*pb_squad_skill;
static cvar_t	*pb_rescue_skill;
static cvar_t	*pb_enemy_skill;

void PocketBotSkillInit (void)
{
	/* Defaults match classic Eraser medium (1). Independent of vanilla `skill`. */
	pb_squad_skill = gi.cvar ("pb_squad_skill", "1", CVAR_ARCHIVE);
	pb_rescue_skill = gi.cvar ("pb_rescue_skill", "1", CVAR_ARCHIVE);
	pb_enemy_skill = gi.cvar ("pb_enemy_skill", "1", CVAR_ARCHIVE);
}

int PocketBotClampSkill (float value)
{
	int	skill_level;

	skill_level = (int)value;
	if (skill_level < 0)
		skill_level = 0;
	if (skill_level > 3)
		skill_level = 3;
	return skill_level;
}

int PocketBotRoleSkillValue (edict_t *bot)
{
	cvar_t	*cv;

	cv = pb_squad_skill;
	if (bot)
	{
		if (bot->flags & FL_POCKETBOT_ENEMY)
			cv = pb_enemy_skill;
		else if (bot->flags & FL_POCKETBOT_RESCUE)
			cv = pb_rescue_skill;
	}

	if (cv)
		return PocketBotClampSkill (cv->value);

	/* Pre-init / missing cvar: fall back to vanilla skill so bots still spawn. */
	if (skill)
		return PocketBotClampSkill (skill->value);
	return 1;
}

void PocketBotApplyRoleSkill (edict_t *bot)
{
	if (!bot || !bot->bot_client || !bot->bot_stats || !bot->botdata)
		return;

	bot->skill_level = PocketBotRoleSkillValue (bot);
	AdjustRatingsToSkill (bot);
}
