/*
 * PocketBot: campaign `skill` (monsters) vs per-role Eraser bot skills.
 */
#ifndef PB_SKILL_H
#define PB_SKILL_H

void	PocketBotSkillInit (void);
int		PocketBotClampSkill (float value);
int		PocketBotRoleSkillValue (edict_t *bot);
void	PocketBotApplyRoleSkill (edict_t *bot);

#endif
