#pragma once

// Kenshi names and colours a gear grade from Gear::level_0_100 (0..100, and
// higher for a few unique weapons). These are the bands the game uses, the
// same cutoffs LtEast's rarity DLL reads and that ItemMarkers copied from it.
// They are wider than the single crafting presets (5, 20, 40, 60, 80, 95):
// a Standard piece can sit anywhere from 36 through 50, including below 40
// when a level bonus pulls a Standard craft down.
//
// 0 Prototype   0-15
// 1 Shoddy     16-35
// 2 Standard   36-50
// 3 High       51-65
// 4 Specialist 66-80
// 5 Masterwork 81 and up

namespace ksm
{

int GradeFloor(int grade);
int GradeIndexFromLevel(int level);
bool LevelMeetsGrade(int level, int minGrade);
const char* GradeName(int grade);

}
