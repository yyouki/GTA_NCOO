#include <cstddef>
#include <cstdint>

#include <mod/amlmod.h>
#include <mod/logger.h>

// Public GTA:SA Android 2.10 declarations. The project is pinned in the CI workflow.
#include "Code/Collision/ColPoint.h"
#include "Code/Core/Wanted.h"
#include "Code/Maths/Vector.h"
#include "Code/Maths/matrix.h"
#include "Code/Peds/Ped.h"
#include "Code/Peds/PedIntelligence.h"
#include "Code/Task/TaskAttack.h"
#include "Code/Task/TaskJumpFall.h"
#include "Code/Task/TaskManager.h"
#include "Code/Task/TaskTypes.h"
#include "Code/Vehicles/Vehicle.h"

MYMOD(net.cowboy69.rusjj.ncoo, GTA NPC Climb Over Obstacles, 1.2, Cowboy69 & RusJJ)
BEGIN_DEPLIST()
    ADD_DEPENDENCY_VER(net.rusjj.aml, 1.0.2.1)
END_DEPLIST()

namespace
{
    using ProcessLineOfSightFn = bool (*)(const CVector&, const CVector&, CColPoint&, CEntity*&,
                                          bool, bool, bool, bool, bool, bool, bool, bool);
    using GetIsLineOfSightClearFn = bool (*)(const CVector&, const CVector&,
                                             bool, bool, bool, bool, bool, bool, bool);
    using SetTaskFn = void (*)(CTaskManager*, CTask*, int, bool);
    using FindPlayerWantedFn = CWanted* (*)(int);
    using TaskNewFn = CTask* (*)(std::size_t);
    using FindPlayerPedFn = CPed* (*)(int);
    using IsPedInControlFn = bool (*)(CPed*);

    // CTaskComplexClimb has no data members of its own. This mirrors the verified
    // CTask -> CTaskComplex -> CTaskComplexJump prefix from the public 2.10 headers.
    struct ClimbTaskMemory
    {
        std::uintptr_t vtable;
        void* parentTask;
        void* subTask;
        std::int32_t forceClimb;
        bool usePlayerLaunchForce;
    };

    static_assert(offsetof(ClimbTaskMemory, parentTask) == sizeof(void*),
                  "Unexpected CTask parent pointer offset");
    static_assert(offsetof(ClimbTaskMemory, subTask) == 2 * sizeof(void*),
                  "Unexpected CTaskComplex subtask pointer offset");
    static_assert(offsetof(ClimbTaskMemory, forceClimb) == 3 * sizeof(void*),
                  "Unexpected CTaskComplexJump force field offset");
    static_assert(offsetof(ClimbTaskMemory, usePlayerLaunchForce) == 3 * sizeof(void*) + sizeof(std::int32_t),
                  "Unexpected CTaskComplexJump launch-force field offset");
    static_assert(sizeof(ClimbTaskMemory) == sizeof(CTaskComplexClimb),
                  "Climb task memory layout differs from the 2.10 ABI declaration");

    void* g_gameHandle = nullptr;
    std::uintptr_t g_climbTaskVtable = 0;
    ProcessLineOfSightFn g_processLineOfSight = nullptr;
    GetIsLineOfSightClearFn g_getIsLineOfSightClear = nullptr;
    SetTaskFn g_setTask = nullptr;
    FindPlayerWantedFn g_findPlayerWanted = nullptr;
    TaskNewFn g_taskNew = nullptr;
    FindPlayerPedFn g_findPlayerPed = nullptr;
    IsPedInControlFn g_isPedInControl = nullptr;
    bool g_hookReady = false;
    CEntity* g_lastTarget = nullptr;

    bool IsPlayerDirectedTaskType(const int taskType)
    {
        switch (taskType)
        {
            case CTaskTypes::TASK_COMPLEX_KILL_PED_ON_FOOT:
            case CTaskTypes::TASK_COMPLEX_KILL_PED_ON_FOOT_MELEE:
            case CTaskTypes::TASK_COMPLEX_KILL_PED_ON_FOOT_ARMED:
            case CTaskTypes::TASK_COMPLEX_DESTROY_CAR:
            case CTaskTypes::TASK_COMPLEX_DESTROY_CAR_MELEE:
            case CTaskTypes::TASK_COMPLEX_DESTROY_CAR_ARMED:
            case CTaskTypes::TASK_KILL_PED_GROUP_ON_FOOT:
            case CTaskTypes::TASK_SIMPLE_FIGHT:
            case CTaskTypes::TASK_SIMPLE_USE_GUN:
                return true;
            default:
                return false;
        }
    }

    bool DoesTaskMeetRequirements(CTask* task)
    {
        if (!task)
            return false;

        const int taskType = task->GetTaskType();

        // Read each target through a declaration-backed accessor, never a guessed byte offset.
        switch (taskType)
        {
            case CTaskTypes::TASK_COMPLEX_KILL_PED_ON_FOOT:
                g_lastTarget = static_cast<CTaskComplexKillPedOnFoot*>(task)->GetTargetPed();
                return g_lastTarget != nullptr;

            case CTaskTypes::TASK_COMPLEX_KILL_PED_ON_FOOT_MELEE:
                g_lastTarget = static_cast<CTaskComplexKillPedOnFootMelee*>(task)->GetTargetPed();
                return g_lastTarget != nullptr;

            case CTaskTypes::TASK_COMPLEX_KILL_PED_ON_FOOT_ARMED:
                g_lastTarget = static_cast<CTaskComplexKillPedOnFootArmed*>(task)->GetTargetPed();
                return g_lastTarget != nullptr;

            case CTaskTypes::TASK_COMPLEX_DESTROY_CAR:
                g_lastTarget = static_cast<CEntity*>(
                    static_cast<CTaskComplexDestroyCar*>(task)->GetTargetVehicle());
                return g_lastTarget != nullptr;

            case CTaskTypes::TASK_COMPLEX_DESTROY_CAR_MELEE:
                g_lastTarget = static_cast<CEntity*>(
                    static_cast<CTaskComplexDestroyCarMelee*>(task)->GetVehicle());
                return g_lastTarget != nullptr;

            case CTaskTypes::TASK_COMPLEX_DESTROY_CAR_ARMED:
                g_lastTarget = static_cast<CEntity*>(
                    static_cast<CTaskComplexDestroyCarArmed*>(task)->GetTargetVehicle());
                return g_lastTarget != nullptr;

            case CTaskTypes::TASK_KILL_PED_GROUP_ON_FOOT:
                g_lastTarget = static_cast<CTaskComplexKillPedGroupOnFoot*>(task)->GetCurrentPed();
                return g_lastTarget != nullptr;

            case CTaskTypes::TASK_SIMPLE_FIGHT:
                g_lastTarget = static_cast<CTaskSimpleFight*>(task)->GetTargetEntityForNCOO();
                return g_lastTarget != nullptr;

            case CTaskTypes::TASK_SIMPLE_USE_GUN:
                g_lastTarget = static_cast<CTaskSimpleUseGun*>(task)->GetTargetEntityForNCOO();
                return g_lastTarget != nullptr;

            default:
                return false;
        }
    }

    bool TaskTreeContainsType(CTask* task, const int taskType)
    {
        // Walk the active task and its subtask chain using the class's virtual interface.
        for (CTask* current = task; current; current = current->GetSubTask())
        {
            if (current->GetTaskType() == taskType)
                return true;
        }
        return false;
    }

    bool PedHasTaskType(CPedIntelligence* intelligence, const int taskType)
    {
        if (!intelligence)
            return false;

        CTaskManager* taskManager = intelligence->GetTaskManager();
        if (!taskManager)
            return false;

        for (int i = 0; i < CTaskManager::TASK_PRIORITY_MAX; ++i)
        {
            if (TaskTreeContainsType(taskManager->GetTask(i), taskType))
                return true;
        }

        for (int i = 0; i < CTaskManager::TASK_SECONDARY_MAX; ++i)
        {
            if (TaskTreeContainsType(taskManager->GetTaskSecondaryAt(i), taskType))
                return true;
        }

        return false;
    }

    bool CanPedClimbNow(CPed* ped)
    {
        if (!ped || !ped->HasFullTransform())
            return false;

        const CVector startPos = ped->GetPosition();
        const CVector& forward = ped->GetMatrix().GetUp();

        const bool upFrontClear3 = g_getIsLineOfSightClear(
            startPos + CVector(0.0f, 0.0f, 2.0f),
            startPos + CVector(0.0f, 0.0f, 2.0f) + forward * 0.5f,
            true, false, false, true, false, true, true);

        CColPoint colPoint;
        CEntity* entity = nullptr;
        const bool downFrontObstacle = g_processLineOfSight(
            startPos - CVector(0.0f, 0.0f, 0.6f),
            startPos - CVector(0.0f, 0.0f, 0.6f) + forward * 3.0f,
            colPoint, entity, true, false, false, true, false, true, true, true);

        // ProcessLineOfSight does not guarantee a hit normal when it returns false.
        const CVector normal = downFrontObstacle ? colPoint.GetNormal() : CVector(0.0f, 0.0f, 1.0f);
        if (downFrontObstacle && upFrontClear3)
        {
            const float angle = DotProduct(forward, normal);
            if (angle > 0.9f || angle < -0.9f)
                return false;
        }

        const bool centerFrontClear = g_getIsLineOfSightClear(
            startPos, startPos + forward * 2.0f,
            true, false, false, true, false, false, true);

        const bool upFrontClear = g_getIsLineOfSightClear(
            startPos + CVector(0.0f, 0.0f, 0.5f),
            startPos + CVector(0.0f, 0.0f, 0.5f) + forward * 3.0f,
            true, false, false, true, false, false, true);

        if (downFrontObstacle && normal.z < 0.75f && centerFrontClear && upFrontClear)
            return true;

        const bool upFrontClear2 = g_getIsLineOfSightClear(
            startPos + CVector(0.0f, 0.0f, 1.0f),
            startPos + CVector(0.0f, 0.0f, 1.0f) + forward * 3.0f,
            true, false, false, true, false, false, true);

        const bool aboveClear = g_getIsLineOfSightClear(
            startPos, startPos + CVector(0.0f, 0.0f, 2.0f),
            true, false, false, true, false, true, true);

        if ((centerFrontClear && upFrontClear && upFrontClear2) || !aboveClear)
            return false;

        return upFrontClear3 && normal.z < 0.75f;
    }

    void ProcessPedClimbIfNeeded(CPed* ped)
    {
        if (!g_hookReady || !ped || !ped->HasFullTransform())
            return;

        CPedIntelligence* intelligence = ped->GetPedIntelligence();
        const int pedType = ped->GetPedType();
        if (!intelligence || pedType == PEDTYPE_PLAYER1 || pedType == PEDTYPE_PLAYER2 ||
            !g_isPedInControl || !g_isPedInControl(ped))
            return;

        if (ped->m_nFlags.bIsStuck || ped->m_nPedFlags.bHeadStuckInCollision ||
            ped->m_nPedFlags.bInVehicle)
            return;

        if (PedHasTaskType(intelligence, CTaskTypes::TASK_COMPLEX_CLIMB))
        {
            ped->SetIsStanding(true);
            return;
        }

        CPed* player = g_findPlayerPed(-1);
        bool copIsPursuingPlayer = false;

        if (ped->m_nPedType == PEDTYPE_COP)
        {
            CWanted* wanted = g_findPlayerWanted(0);
            copIsPursuingPlayer = wanted && wanted->m_nWantedLevel > 0;
        }

        if (copIsPursuingPlayer)
        {
            g_lastTarget = player;
        }
        else
        {
            g_lastTarget = nullptr;
            CTaskManager* taskManager = intelligence->GetTaskManager();
            if (!taskManager)
                return;

            bool foundTargetTask = false;
            const int slotCount = CTaskManager::TASK_PRIORITY_MAX > CTaskManager::TASK_SECONDARY_MAX
                ? CTaskManager::TASK_PRIORITY_MAX
                : CTaskManager::TASK_SECONDARY_MAX;

            // Preserve primary-before-secondary priority for each corresponding slot.
            for (int i = 0; i < slotCount && !foundTargetTask; ++i)
            {
                CTask* primaryTask = i < CTaskManager::TASK_PRIORITY_MAX
                    ? taskManager->GetTask(i)
                    : nullptr;

                if (primaryTask)
                {
                    foundTargetTask = DoesTaskMeetRequirements(primaryTask);
                }
                else if (i < CTaskManager::TASK_SECONDARY_MAX)
                {
                    foundTargetTask = DoesTaskMeetRequirements(taskManager->GetTaskSecondaryAt(i));
                }
            }

            if (!foundTargetTask)
                return;
        }

        if (!g_lastTarget)
            return;

        const CVector& pedPosition = ped->GetPosition();
        const CVector& targetPosition = g_lastTarget->GetPosition();
        const float dx = pedPosition.x - targetPosition.x;
        const float dy = pedPosition.y - targetPosition.y;
        const float dz = pedPosition.z - targetPosition.z;

        if (dz > 4.0f || (dx * dx + dy * dy + dz * dz) < 4.0f)
            return;

        if (!CanPedClimbNow(ped))
            return;

        CTaskManager* taskManager = intelligence->GetTaskManager();
        if (!taskManager)
            return;

        CTask* climbTask = g_taskNew(sizeof(CTaskComplexClimb));
        if (!climbTask)
            return;

        ClimbTaskMemory* memory = reinterpret_cast<ClimbTaskMemory*>(climbTask);
        memory->vtable = g_climbTaskVtable;
        memory->parentTask = nullptr;
        memory->subTask = nullptr;
        memory->forceClimb = 1; // CLIMB_FORCE in GTA:SA 2.10.
        memory->usePlayerLaunchForce = false;

        g_setTask(taskManager, climbTask, CTaskManager::TASK_PRIORITY_EVENT_RESPONSE_TEMP, false);

        const CVector& moveSpeed = ped->GetMoveSpeed();
        const float speedSquared = moveSpeed.x * moveSpeed.x +
                                   moveSpeed.y * moveSpeed.y +
                                   moveSpeed.z * moveSpeed.z;

        if (speedSquared < 0.0001f)
        {
            const CVector& up = ped->GetMatrix().GetUp();
            const CVector boost = CVector(0.0f, 0.0f, 0.08f) + up * 0.1f;
            ped->SetMoveSpeed(CVector(moveSpeed.x + boost.x,
                                      moveSpeed.y + boost.y,
                                      moveSpeed.z + boost.z));
        }

        ped->SetIsStanding(false);
    }
}

/////////////////////////////////////////////////////////////////////////////
///////////////////////////////     Hooks     ///////////////////////////////
/////////////////////////////////////////////////////////////////////////////
DECL_HOOKv(ProcessPedControl, CPed* ped)
{
    ProcessPedClimbIfNeeded(ped);
    ProcessPedControl(ped);
}

/////////////////////////////////////////////////////////////////////////////
///////////////////////////////     Main     ////////////////////////////////
/////////////////////////////////////////////////////////////////////////////
ON_MOD_PRELOAD()
{
    logger->SetTag("NCOO");

    g_gameHandle = aml->GetLibHandle("libGTASA.so");
    if (!g_gameHandle)
    {
        logger->Error("libGTASA.so was not found; NCOO was not activated.");
        return;
    }

    g_processLineOfSight = reinterpret_cast<ProcessLineOfSightFn>(
        aml->GetSym(g_gameHandle, "_ZN6CWorld18ProcessLineOfSightERK7CVectorS2_R9CColPointRP7CEntitybbbbbbbb"));

    g_getIsLineOfSightClear = reinterpret_cast<GetIsLineOfSightClearFn>(
        aml->GetSym(g_gameHandle, "_ZN6CWorld21GetIsLineOfSightClearERK7CVectorS2_bbbbbbb"));

    g_setTask = reinterpret_cast<SetTaskFn>(
        aml->GetSym(g_gameHandle, "_ZN12CTaskManager7SetTaskEP5CTaskib"));

    g_findPlayerWanted = reinterpret_cast<FindPlayerWantedFn>(
        aml->GetSym(g_gameHandle, "_Z16FindPlayerWantedi"));

#if defined(__aarch64__)
    g_taskNew = reinterpret_cast<TaskNewFn>(
        aml->GetSym(g_gameHandle, "_ZN5CTasknwEm"));
#else
    g_taskNew = reinterpret_cast<TaskNewFn>(
        aml->GetSym(g_gameHandle, "_ZN5CTasknwEj"));
#endif

    g_findPlayerPed = reinterpret_cast<FindPlayerPedFn>(
        aml->GetSym(g_gameHandle, "_Z13FindPlayerPedi"));

    g_isPedInControl = reinterpret_cast<IsPedInControlFn>(
        aml->GetSym(g_gameHandle, "_ZN4CPed14IsPedInControlEv"));

    const std::uintptr_t climbVtable = aml->GetSym(g_gameHandle, "_ZTV17CTaskComplexClimb");
    if (climbVtable)
        g_climbTaskVtable = climbVtable + 2 * sizeof(void*);

    const std::uintptr_t processPedControl = aml->GetSym(
        g_gameHandle, "_ZN4CPed14ProcessControlEv");

    if (!g_processLineOfSight || !g_getIsLineOfSightClear || !g_setTask ||
        !g_findPlayerWanted || !g_taskNew || !g_findPlayerPed || !g_isPedInControl ||
        !g_climbTaskVtable || !processPedControl)
    {
        logger->Error("Required GTA:SA 2.10 symbols are missing; NCOO hook was not installed.");
        return;
    }

    g_hookReady = true;
    HOOK(ProcessPedControl, processPedControl);
}
