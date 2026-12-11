#include "grade.h"

namespace ksm
{
namespace
{

int ClampGrade(int grade)
{
    if (grade < 0)
    {
        return 0;
    }
    if (grade > 5)
    {
        return 5;
    }
    return grade;
}

}

int GradeFloor(int grade)
{
    static const int kFloors[6] = { 0, 16, 36, 51, 66, 81 };
    return kFloors[ClampGrade(grade)];
}

int GradeIndexFromLevel(int level)
{
    if (level < 0)
    {
        return -1;
    }
    if (level <= 15)
    {
        return 0;
    }
    if (level <= 35)
    {
        return 1;
    }
    if (level <= 50)
    {
        return 2;
    }
    if (level <= 65)
    {
        return 3;
    }
    if (level <= 80)
    {
        return 4;
    }
    return 5;
}

bool LevelMeetsGrade(int level, int minGrade)
{
    if (level < 0)
    {
        return false;
    }
    return level >= GradeFloor(minGrade);
}

const char* GradeName(int grade)
{
    static const char* kNames[6] = {
        "Prototype",
        "Shoddy",
        "Standard",
        "High",
        "Specialist",
        "Masterwork"
    };
    return kNames[ClampGrade(grade)];
}

}
