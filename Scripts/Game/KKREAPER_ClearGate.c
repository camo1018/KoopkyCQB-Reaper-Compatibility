// While a Clear, Garrison, or Attack order is running, Reaper Improved AI's
// combat changes are held off for that group. They run again when the last
// such order on that group ends. A wedge Reaper put on the group is put back,
// and the morale fire rate is applied again.

class KKREAPER_ClearState
{
	int m_iDepth;
	bool m_bHeldFormation;
	bool m_bGroupWasWedge;
	bool m_bMoveLocked;
	string m_sGroupFormation;
	ref array<int> m_aWedgeHandlers = new array<int>();
	ref set<AIAgent> m_aReleased = new set<AIAgent>();
}

class KKREAPER_ClearGate
{
	protected static const string WEDGE = "Wedge";
	protected static const string COLUMN = "StaggeredColumn";

	protected static ref map<SCR_AIGroup, ref KKREAPER_ClearState> s_States =
		new map<SCR_AIGroup, ref KKREAPER_ClearState>();

	static bool IsGroup(SCR_AIGroup group)
	{
		if (!group)
			return false;

		return s_States.Get(group) != null;
	}

	static bool Affects(AIAgent agent)
	{
		if (!agent)
			return false;

		SCR_AIGroup group = SCR_AIGroup.Cast(agent);
		if (!group)
			group = SCR_AIGroup.Cast(agent.GetParentGroup());

		return IsGroup(group);
	}

	static bool AffectsEntity(IEntity body)
	{
		if (!body)
			return false;

		AIControlComponent control = AIControlComponent.Cast(
			body.FindComponent(AIControlComponent)
		);
		if (!control)
			return false;

		return Affects(control.GetAIAgent());
	}

	// This soldier is on a clear or garrison, including the walk in and
	// the moment before the group gate is up.
	static bool HouseOwns(AIAgent agent)
	{
		if (!KK_GarrisonHold.UseRoomCombat())
			return false;

		if (KK_GarrisonHold.OrderOwnsBehavior(agent))
			return true;

		if (!agent)
			return false;

		return KK_GarrisonHold.OrderOwnsBehavior(agent.GetControlledEntity());
	}

	static bool HouseOwnsEntity(IEntity body)
	{
		return KK_GarrisonHold.UseRoomCombat() &&
			KK_GarrisonHold.OrderOwnsBehavior(body);
	}

	// Koopky writes recognition on a clear, a garrison, and an attack.
	// Reaper's bolt-action check writes 3.0 on its own timer, so that
	// write has to stay off for every one of those orders.
	static bool HoldsPerception(IEntity body)
	{
		if (!body)
			return false;

		if (HouseOwnsEntity(body) || AffectsEntity(body))
			return true;

		return KK_GarrisonHold.IsAttackSearch(body);
	}

	static bool MoveLocked(AIAgent agent)
	{
		if (!agent)
			return false;

		SCR_AIGroup group = SCR_AIGroup.Cast(agent);
		if (!group)
			group = SCR_AIGroup.Cast(agent.GetParentGroup());

		if (!group)
			return false;

		KKREAPER_ClearState state = s_States.Get(group);
		return state && state.m_bMoveLocked;
	}

	static bool MoveLockedEntity(IEntity body)
	{
		if (!body)
			return false;

		AIAgent agent = AIAgent.Cast(body);
		if (!agent)
		{
			AIControlComponent control = AIControlComponent.Cast(
				body.FindComponent(AIControlComponent)
			);
			if (control)
				agent = control.GetAIAgent();
		}

		return MoveLocked(agent);
	}

	// Take cover sets this while it still owns the route. The fight at the
	// point clears it, so the attack can shoot from there. Advance and Bound
	// never set it. Clear and Garrison never set it either.
	static void SetMoveLocked(SCR_AIGroup group, bool locked)
	{
		if (!group)
			return;

		KKREAPER_ClearState state = s_States.Get(group);
		if (!state)
			return;

		state.m_bMoveLocked = locked;
	}

	static bool Begin(SCR_AIGroup group)
	{
		if (!group || !Replication.IsServer())
			return false;

		KKREAPER_ClearState existing = s_States.Get(group);
		if (existing)
		{
			existing.m_iDepth++;
			return true;
		}

		KKREAPER_ClearState state = new KKREAPER_ClearState();
		state.m_iDepth = 1;
		s_States.Set(group, state);
		HoldFormation(group, state);
		ReleaseNewSoldiers(group, state);

		SCR_AIGroupUtilityComponent utility = GroupUtility(group);
		if (utility)
			utility.KKREAPER_OnClearBegan();

		if (SCR_BaseGameMode.KK_LogEnabled())
			PrintFormat("KKREAPER: Paused Reaper Improved AI for %1", group);
		return true;
	}

	static void End(SCR_AIGroup group)
	{
		if (!group || !Replication.IsServer())
			return;

		KKREAPER_ClearState state = s_States.Get(group);
		if (!state)
			return;

		state.m_iDepth--;
		if (state.m_iDepth > 0)
			return;

		RestoreFormation(group, state);
		s_States.Remove(group);

		SCR_AIGroupUtilityComponent utility = GroupUtility(group);
		if (utility)
			utility.KKREAPER_OnClearEnded();

		if (SCR_BaseGameMode.KK_LogEnabled())
			PrintFormat("KKREAPER: Restored Reaper Improved AI for %1", group);
	}

	static void CaptureLate(SCR_AIGroup group)
	{
		if (!group || !Replication.IsServer())
			return;

		KKREAPER_ClearState state = s_States.Get(group);
		if (!state)
			return;

		ReleaseNewSoldiers(group, state);
	}

	protected static SCR_AIGroupUtilityComponent GroupUtility(SCR_AIGroup group)
	{
		return SCR_AIGroupUtilityComponent.Cast(
			group.FindComponent(SCR_AIGroupUtilityComponent)
		);
	}

	protected static SCR_AIUtilityComponent SoldierUtility(AIAgent agent)
	{
		SCR_AIUtilityComponent utility = SCR_AIUtilityComponent.Cast(
			agent.FindComponent(SCR_AIUtilityComponent)
		);
		if (utility)
			return utility;

		IEntity body = agent.GetControlledEntity();
		if (!body)
			return null;

		return SCR_AIUtilityComponent.Cast(
			body.FindComponent(SCR_AIUtilityComponent)
		);
	}

	protected static void ReleaseNewSoldiers(SCR_AIGroup group, KKREAPER_ClearState state)
	{
		array<AIAgent> agents = {};
		group.GetAgents(agents);

		foreach (AIAgent agent : agents)
		{
			if (!agent || state.m_aReleased.Contains(agent))
				continue;

			SCR_AIUtilityComponent utility = SoldierUtility(agent);
			if (!utility)
				continue;

			state.m_aReleased.Insert(agent);

			if (utility.m_CombatMoveState)
			{
				utility.m_CombatMoveState.CancelRequest();
				utility.m_CombatMoveState.ReleaseCover();
			}

			array<ref AIActionBase> waits = {};
			utility.FindActionsOfType(REAPER_AI_DoorPassageWaitBehavior, waits);
			foreach (AIActionBase action : waits)
			{
				SCR_AIBehaviorBase wait = SCR_AIBehaviorBase.Cast(action);
				if (wait)
					wait.Complete();
			}
		}
	}

	protected static void HoldFormation(SCR_AIGroup group, KKREAPER_ClearState state)
	{
		AIFormationComponent formationComponent = group.GetFormationComponent();
		AIGroupMovementComponent movement = AIGroupMovementComponent.Cast(
			group.FindComponent(AIGroupMovementComponent)
		);

		if (formationComponent)
		{
			AIFormationDefinition current = formationComponent.GetFormation();
			if (current)
				state.m_sGroupFormation = current.GetName();
		}

		if (movement)
		{
			int nextHandlerId = 0;
			while (movement.GetMoveHandlerAgentCount(nextHandlerId) != -1)
			{
				AIFormationDefinition handlerFormation = movement.GetFormationDefinition(nextHandlerId);
				if (handlerFormation && handlerFormation.GetName() == WEDGE)
					state.m_aWedgeHandlers.Insert(nextHandlerId);

				nextHandlerId++;
			}
		}

		bool groupWasWedge = state.m_sGroupFormation == WEDGE;
		if (!groupWasWedge && state.m_aWedgeHandlers.IsEmpty())
			return;

		state.m_bHeldFormation = true;
		state.m_bGroupWasWedge = groupWasWedge;

		if (groupWasWedge && formationComponent)
			formationComponent.SetFormation(COLUMN);

		if (!movement)
			return;

		foreach (int handlerId : state.m_aWedgeHandlers)
			movement.SetFormationDefinition(handlerId, COLUMN);
	}

	protected static void RestoreFormation(SCR_AIGroup group, KKREAPER_ClearState state)
	{
		if (!state.m_bHeldFormation)
			return;

		AIFormationComponent formationComponent = group.GetFormationComponent();
		AIGroupMovementComponent movement = AIGroupMovementComponent.Cast(
			group.FindComponent(AIGroupMovementComponent)
		);

		if (formationComponent)
		{
			if (state.m_bGroupWasWedge)
				formationComponent.SetFormation(WEDGE);
			else if (state.m_sGroupFormation != string.Empty)
				formationComponent.SetFormation(state.m_sGroupFormation);
		}

		if (!movement)
			return;

		foreach (int handlerId : state.m_aWedgeHandlers)
			movement.SetFormationDefinition(handlerId, WEDGE);

		if (!state.m_bGroupWasWedge)
			return;

		int nextHandlerId = 0;
		while (movement.GetMoveHandlerAgentCount(nextHandlerId) != -1)
		{
			AIFormationDefinition handlerFormation = movement.GetFormationDefinition(nextHandlerId);
			if (handlerFormation && handlerFormation.GetName() == COLUMN)
				movement.SetFormationDefinition(nextHandlerId, WEDGE);

			nextHandlerId++;
		}
	}
}

modded class REAPER_AI_PlayerCommandPriority
{
	// A player command that should keep the route. Reaper stands down for that
	// group, and comes back when the order ends.
	override static bool REAPER_AI_ShouldPreservePlayerMovement(AIAgent agent)
	{
		if (KKREAPER_ClearGate.Affects(agent))
			return true;

		if (!REAPER_AI_HasPlayerWaypoint(agent))
			return false;

		SCR_AIUtilityComponent utility = SCR_AIUtilityComponent.Cast(
			agent.FindComponent(SCR_AIUtilityComponent)
		);
		if (!utility || !utility.m_ThreatSystem)
			return true;

		EAIThreatState threatState = utility.m_ThreatSystem.GetState();
		return threatState != EAIThreatState.ALERTED && threatState != EAIThreatState.THREATENED;
	}
}

modded class SCR_AIGroup
{
	override void OnAgentAdded(AIAgent child)
	{
		if (KKREAPER_ClearGate.IsGroup(this))
		{
			vanilla.OnAgentAdded(child);
			return;
		}

		super.OnAgentAdded(child);
	}
}

modded class SCR_AIGroupUtilityComponent
{
	void KKREAPER_OnClearBegan()
	{
		KKREAPER_UseBaseFireRate();
	}

	void KKREAPER_OnClearEnded()
	{
		UpdateThreatMeasure();
	}

	protected override void UpdateThreatMeasure()
	{
		super.UpdateThreatMeasure();

		if (KKREAPER_ClearGate.Affects(GetAIAgent()))
			KKREAPER_UseBaseFireRate();
	}

	override void SetFireRateCoef(float coef = 1, bool overridePersistent = false)
	{
		super.SetFireRateCoef(coef, overridePersistent);

		if (KKREAPER_ClearGate.Affects(GetAIAgent()))
			KKREAPER_UseBaseFireRate();
	}

	protected void KKREAPER_UseBaseFireRate()
	{
		foreach (SCR_AIInfoComponent info : m_aInfoComponents)
		{
			if (!info)
				continue;

			SCR_AICombatComponent combat = info.GetCombatComponent();
			if (combat)
				combat.SetGroupFireRateCoef(m_fFireRateCoef);
		}
	}
}

modded class SCR_AIGroupInfoComponent
{
	override bool IsGrenadeThrowAllowed(AIAgent soldierAgent)
	{
		if (m_UtilityComponent && KKREAPER_ClearGate.Affects(m_UtilityComponent.GetAIAgent()))
			return vanilla.IsGrenadeThrowAllowed(soldierAgent);

		return super.IsGrenadeThrowAllowed(soldierAgent);
	}

	override void OnAgentSelectedGrenade(AIAgent soldierAgent)
	{
		if (m_UtilityComponent && KKREAPER_ClearGate.Affects(m_UtilityComponent.GetAIAgent()))
		{
			vanilla.OnAgentSelectedGrenade(soldierAgent);
			return;
		}

		super.OnAgentSelectedGrenade(soldierAgent);
	}
}

// The 150-second cover timeout lives here, including on suppressive
// movement. A gated order, and a soldier Koopky is already holding,
// never reach that timeout.
modded class SCR_AICombatMoveLogicBase
{
	override protected ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		IEntity body;
		if (owner)
			body = owner.GetControlledEntity();

		// The last step onto the cover, and the wait before the sprint,
		// are Koopky's combat move. Holding this node leaves that request
		// running. Reaper's own strafe does not replace it.
		if (KKREAPER_CoverCombatMove(body) || KKREAPER_CoverCombatMove(owner))
			return ENodeResult.RUNNING;

		if (KKREAPER_HoldCombatMove(owner, body))
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			return ENodeResult.RUNNING;
		}

		if (KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}

	protected bool KKREAPER_HoldCombatMove(AIAgent owner, IEntity body)
	{
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.MoveLocked(owner))
			return true;

		if (
			KK_GarrisonHold.IsCoverScramble(body) ||
			KK_GarrisonHold.IsCoverScramble(owner) ||
			KK_GarrisonHold.IsBoundSprint(body) ||
			KK_GarrisonHold.IsBoundSprint(owner) ||
			KK_GarrisonHold.IsRecalled(body) ||
			KK_GarrisonHold.IsRecalled(owner) ||
			KK_GarrisonHold.IsPinned(body) ||
			KK_GarrisonHold.IsPinned(owner) ||
			KK_GarrisonHold.IsEngageStopped(body) ||
			KK_GarrisonHold.IsEngageStopped(owner) ||
			KK_GarrisonHold.IsAttackSearch(body) ||
			KK_GarrisonHold.IsAttackSearch(owner)
		)
			return true;

		bool advancing =
			(KK_GarrisonHold.IsAdvancing(body) || KK_GarrisonHold.IsAdvancing(owner)) &&
			!KK_GarrisonHold.IsCoverApproach(body) &&
			!KK_GarrisonHold.IsCoverApproach(owner);
		return advancing;
	}
}

modded class SCR_AICombatMoveLogic_Attack
{
	protected bool KKREAPER_Clearing()
	{
		return m_Utility && KKREAPER_ClearGate.Affects(m_Utility.GetAIAgent());
	}

	protected bool KKREAPER_BoundSprint()
	{
		if (KK_GarrisonHold.IsBoundSprint(m_MyEntity))
			return true;

		if (!m_Utility)
			return false;

		return KK_GarrisonHold.IsBoundSprint(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.IsBoundSprint(m_Utility.GetOwner());
	}

	protected override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		IEntity body;
		if (owner)
			body = owner.GetControlledEntity();

		// The sprint to the cover hold. Reaper's strafe would leave that line.
		if (KK_GarrisonHold.IsCoverScramble(body) || KK_GarrisonHold.IsCoverScramble(owner))
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			return ENodeResult.RUNNING;
		}

		// The wait before that sprint, and the last step onto the spot,
		// are Koopky's combat move. Holding this node leaves that request
		// running. Reaper's own strafe does not replace it.
		if (KKREAPER_CoverCombatMove(body) || KKREAPER_CoverCombatMove(owner))
			return ENodeResult.RUNNING;

		// The sprint still has to stay a sprint. Reaper aims that step at
		// the enemy and it becomes a sidestep.
		if (KK_GarrisonHold.IsBoundSprint(body) || KK_GarrisonHold.IsBoundSprint(owner))
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			KKREAPER_KeepBoundSprint(owner);
			return ENodeResult.RUNNING;
		}

		// A man walked back keeps that run. His own combat move stays off.
		if (KK_GarrisonHold.IsRecalled(body) || KK_GarrisonHold.IsRecalled(owner))
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			KKREAPER_KeepRecall(owner);
			return ENodeResult.RUNNING;
		}

		// A pair still planted on the way has to stay there.
		if (KK_GarrisonHold.IsPinned(body) || KK_GarrisonHold.IsPinned(owner))
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			KKREAPER_HoldPinned(owner);
			return ENodeResult.RUNNING;
		}

		// The engage stop is only a speed cap. Reaper would turn it into
		// a strafe.
		if (KK_GarrisonHold.IsEngageStopped(body) || KK_GarrisonHold.IsEngageStopped(owner))
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			KKREAPER_HoldEngageStop(owner);
			return ENodeResult.RUNNING;
		}

		if (KKREAPER_ClearGate.MoveLocked(owner))
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			KKREAPER_KeepBoundSprint(owner);
			return ENodeResult.RUNNING;
		}

		// The route is the move for the whole clear or garrison.
		if (KKREAPER_ClearGate.HouseOwns(owner))
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			return ENodeResult.RUNNING;
		}

		// An Attack keeps moving through a fight. Reaper's combat move
		// would walk that push off the route, so the node stays held
		// while the order is running. The attack can still shoot.
		if (
			KK_GarrisonHold.IsAttackSearch(body) ||
			KK_GarrisonHold.IsAttackSearch(owner)
		)
		{
			if (m_State && m_State.IsExecutingRequest())
				m_State.CancelRequest();

			return ENodeResult.RUNNING;
		}

		if (KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}

	protected override bool ResolveFailMoveIfNoCover()
	{
		if (KKREAPER_Clearing())
			return vanilla.ResolveFailMoveIfNoCover();

		return super.ResolveFailMoveIfNoCover();
	}

	protected override float ResolveStoppedWaitTime(bool inCover, EAIThreatState threat, EWeaponType weaponType)
	{
		if (KKREAPER_Clearing())
			return vanilla.ResolveStoppedWaitTime(inCover, threat, weaponType);

		return super.ResolveStoppedWaitTime(inCover, threat, weaponType);
	}

	protected override void PushRequestMove()
	{
		// The bound is the sprint. A combat move from here is the strafe
		// toward the enemy, and that strafe will not take a sprint.
		if (KKREAPER_BoundSprint())
			return;

		if (m_Utility && KKREAPER_ClearGate.MoveLocked(m_Utility.GetAIAgent()))
			return;

		if (KKREAPER_ClearGate.HouseOwnsEntity(m_MyEntity))
			return;

		if (
			KK_GarrisonHold.IsAttackSearch(m_MyEntity) ||
			(m_Utility && KK_GarrisonHold.IsAttackSearch(m_Utility.m_OwnerEntity))
		)
			return;

		if (KKREAPER_Clearing())
		{
			vanilla.PushRequestMove();
			return;
		}

		super.PushRequestMove();
	}

	protected override void PushRequestLeaveUselessCover()
	{
		if (KKREAPER_Clearing())
		{
			vanilla.PushRequestLeaveUselessCover();
			return;
		}

		super.PushRequestLeaveUselessCover();
	}

	protected override bool SuppressedInCoverCondition()
	{
		if (!KKREAPER_Clearing())
			return super.SuppressedInCoverCondition();

		if (KK_GarrisonHold.IsPinned(m_MyEntity))
			return false;

		if (m_Utility && KK_GarrisonHold.IsPinned(m_Utility.GetOwner()))
			return false;

		return vanilla.SuppressedInCoverCondition();
	}

	protected override bool CurrentCoverUselessCondition()
	{
		if (KKREAPER_Clearing())
			return vanilla.CurrentCoverUselessCondition();

		return super.CurrentCoverUselessCondition();
	}

	protected override bool MoveToNextPosCondition()
	{
		if (KKREAPER_Clearing())
			return vanilla.MoveToNextPosCondition();

		return super.MoveToNextPosCondition();
	}
}

modded class SCR_AICalculateCoverQueryProps_CombatMove
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.MoveLocked(owner))
			return ENodeResult.FAIL;

		if (KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}
}

modded class SCR_AIFindCover
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.MoveLocked(owner))
			return ENodeResult.FAIL;

		if (KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}
}

modded class SCR_AIGetCoverParameters
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.MoveLocked(owner))
			return ENodeResult.FAIL;

		if (KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}
}

modded class SCR_AISetStance
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		IEntity stanceBody;
		if (owner)
			stanceBody = owner.GetControlledEntity();

		if (
			KK_GarrisonHold.IsPinned(stanceBody) ||
			KK_GarrisonHold.IsPinned(owner) ||
			KK_GarrisonHold.IsCoverApproach(stanceBody) ||
			KK_GarrisonHold.IsCoverApproach(owner)
		)
			return ENodeResult.SUCCESS;

		if (KKREAPER_ClearGate.HouseOwns(owner))
			return ENodeResult.SUCCESS;

		if (KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}
}

modded class SCR_AIGetCombatMovementParameters
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.MoveLocked(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		if (KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}
}

modded class SCR_AIGetCombatMoveRequestParameters_Move
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.MoveLocked(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		if (KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}
}

modded class SCR_AISwitchMagazine
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.Affects(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}
}

modded class SCR_AIDecoWeaponUnobstructed
{
	override bool TestFunction(AIAgent owner)
	{
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.Affects(owner))
			return vanilla.TestFunction(owner);

		return super.TestFunction(owner);
	}
}

modded class REAPER_AI_DoorPassageWaitBehavior
{
	override float CustomEvaluate()
	{
		if (
			m_Utility &&
			(
				KKREAPER_ClearGate.HouseOwns(m_Utility.GetAIAgent()) ||
				KKREAPER_ClearGate.Affects(m_Utility.GetAIAgent())
			)
		)
		{
			Complete();
			return 0;
		}

		return super.CustomEvaluate();
	}
}

[BaseContainerProps()]
modded class SCR_AIGoalReaction_OpenNavlinkDoor
{
	override void PerformReaction(notnull SCR_AIUtilityComponent utility, SCR_AIMessageBase message)
	{
		if (
			KKREAPER_ClearGate.HouseOwns(utility.GetAIAgent()) ||
			KKREAPER_ClearGate.Affects(utility.GetAIAgent())
		)
		{
			vanilla.PerformReaction(utility, message);
			return;
		}

		super.PerformReaction(utility, message);
	}
}

modded class SCR_DoorUserAction
{
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		AIAgent agent;
		if (pUserEntity)
		{
			AIControlComponent control = AIControlComponent.Cast(
				pUserEntity.FindComponent(AIControlComponent)
			);
			if (control)
				agent = control.GetAIAgent();
		}

		if (KKREAPER_ClearGate.HouseOwns(agent) || KKREAPER_ClearGate.Affects(agent))
		{
			vanilla.PerformAction(pOwnerEntity, pUserEntity);
			return;
		}

		super.PerformAction(pOwnerEntity, pUserEntity);
	}
}

modded class SCR_AIThrowGrenadeToBehavior
{
	protected bool KKREAPER_Clearing()
	{
		return m_Utility && KKREAPER_ClearGate.Affects(m_Utility.GetAIAgent());
	}

	override float CustomEvaluate()
	{
		if (KKREAPER_Clearing() || (m_Utility && KKREAPER_ClearGate.HouseOwns(m_Utility.GetAIAgent())))
			return 0;

		return super.CustomEvaluate();
	}

	override void OnActionSelected()
	{
		if (KKREAPER_Clearing())
		{
			vanilla.OnActionSelected();
			return;
		}

		super.OnActionSelected();
	}

	override void OnActionExecuted()
	{
		if (KKREAPER_Clearing())
		{
			vanilla.OnActionExecuted();
			return;
		}

		super.OnActionExecuted();
	}

	override void OnActionDeselected()
	{
		if (KKREAPER_Clearing())
		{
			vanilla.OnActionDeselected();
			return;
		}

		super.OnActionDeselected();
	}

	override void OnActionCompleted()
	{
		if (KKREAPER_Clearing())
		{
			vanilla.OnActionCompleted();
			return;
		}

		super.OnActionCompleted();
	}

	override void OnActionFailed()
	{
		if (KKREAPER_Clearing())
		{
			vanilla.OnActionFailed();
			return;
		}

		super.OnActionFailed();
	}
}

modded class SCR_AIMedicHealBehavior
{
	override float CustomEvaluate()
	{
		if (m_Utility && KKREAPER_ClearGate.Affects(m_Utility.GetAIAgent()))
		{
			// Reaper's medic hold-back is off for the order. Koopky still
			// keeps the normal medic action off, or that skip would start it.
			if (KK_GarrisonHold.ClearHealSuppressed(m_Utility))
				return 0;

			return vanilla.CustomEvaluate();
		}

		return super.CustomEvaluate();
	}
}

modded class SCR_AIHealActivitySmokeCoverFeature
{
	override bool ExecuteForActivity(SCR_AIActivityBase activity, int maxPositionCount = 3)
	{
		if (activity && activity.m_Utility && KKREAPER_ClearGate.Affects(activity.m_Utility.GetAIAgent()))
			return vanilla.ExecuteForActivity(activity, maxPositionCount);

		return super.ExecuteForActivity(activity, maxPositionCount);
	}
}

modded class SCR_AIActivitySmokeCoverFeature
{
	override bool Execute(
		notnull SCR_AIGroupUtilityComponent groupUtility,
		vector targetPosition,
		SCR_AIActivitySmokeCoverFeatureProperties smokeCoverProperties,
		notnull array<AIAgent> avoidAgents,
		notnull array<AIAgent> excludeAgents,
		int maxPositionCount = 1,
		SCR_AIActivityBase contextActivity = null)
	{
		if (KKREAPER_ClearGate.Affects(groupUtility.GetAIAgent()))
			return false;

		return super.Execute(
			groupUtility,
			targetPosition,
			smokeCoverProperties,
			avoidAgents,
			excludeAgents,
			maxPositionCount,
			contextActivity
		);
	}
}

modded class SCR_AIGroupTargetClusterProcessor
{
	override SCR_AIActivityBase TryCreateActivityForState(
		SCR_AITargetClusterState s,
		EAITargetClusterState estate,
		notnull TFireteamLockRefArray inFtsMain,
		notnull TFireteamLockRefArray inFtsAux)
	{
		if (m_Utility && KKREAPER_ClearGate.Affects(m_Utility.GetAIAgent()))
			return vanilla.TryCreateActivityForState(s, estate, inFtsMain, inFtsAux);

		return super.TryCreateActivityForState(s, estate, inFtsMain, inFtsAux);
	}
}

modded class KK_ClearBuildingActivity
{
	protected bool m_bKKREAPER_Suspended;

	override void OnActionSelected()
	{
		super.OnActionSelected();
		KKREAPER_TrySuspend();
	}

	override float CustomEvaluate()
	{
		float score = super.CustomEvaluate();

		if (m_bKKREAPER_Suspended)
			KKREAPER_ClearGate.CaptureLate(m_Group);

		return score;
	}

	override void OnActionDeselected()
	{
		super.OnActionDeselected();
		KKREAPER_TryResume();
	}

	override void OnActionFailed()
	{
		super.OnActionFailed();
		KKREAPER_TryResume();
	}

	override void OnActionRemoved()
	{
		super.OnActionRemoved();
		KKREAPER_TryResume();
	}

	override void Supersede()
	{
		super.Supersede();
		KKREAPER_TryResume();
	}

	protected void KKREAPER_TrySuspend()
	{
		if (m_bKKREAPER_Suspended || !IsLive())
			return;

		if (KKREAPER_ClearGate.Begin(m_Group))
			m_bKKREAPER_Suspended = true;
	}

	// A restart that keeps this same activity is not a cancel. Reaper stays
	// paused until this clear is finished, cancelled, or replaced.
	protected void KKREAPER_TryResume()
	{
		if (!m_bKKREAPER_Suspended || IsLive())
			return;

		m_bKKREAPER_Suspended = false;
		KKREAPER_ClearGate.End(m_Group);
	}
}

modded class KK_GarrisonBuildingActivity
{
	protected bool m_bKKREAPER_Suspended;

	override void OnActionSelected()
	{
		super.OnActionSelected();
		KKREAPER_TrySuspend();
	}

	override float CustomEvaluate()
	{
		float score = super.CustomEvaluate();

		if (m_bKKREAPER_Suspended)
			KKREAPER_ClearGate.CaptureLate(m_Group);

		return score;
	}

	override void OnActionDeselected()
	{
		super.OnActionDeselected();
		KKREAPER_TryResume();
	}

	override void OnActionFailed()
	{
		super.OnActionFailed();
		KKREAPER_TryResume();
	}

	override void OnActionRemoved()
	{
		super.OnActionRemoved();
		KKREAPER_TryResume();
	}

	override void Supersede()
	{
		super.Supersede();
		KKREAPER_TryResume();
	}

	protected void KKREAPER_TrySuspend()
	{
		if (m_bKKREAPER_Suspended || !IsLive())
			return;

		if (KKREAPER_ClearGate.Begin(m_Group))
			m_bKKREAPER_Suspended = true;
	}

	// A restart that keeps this same activity is not a cancel. Reaper stays
	// paused until this garrison is finished, cancelled, or replaced.
	protected void KKREAPER_TryResume()
	{
		if (!m_bKKREAPER_Suspended || IsLive())
			return;

		m_bKKREAPER_Suspended = false;
		KKREAPER_ClearGate.End(m_Group);
	}
}

modded class KK_AttackActivity
{
	protected bool m_bKKREAPER_Suspended;

	override void OnActionSelected()
	{
		super.OnActionSelected();
		KKREAPER_TrySuspend();
	}

	override float CustomEvaluate()
	{
		float score = super.CustomEvaluate();
		KKREAPER_SyncSuspend();
		return score;
	}

	override void OnActionDeselected()
	{
		super.OnActionDeselected();
		KKREAPER_TryResume();
	}

	override void OnActionFailed()
	{
		super.OnActionFailed();
		KKREAPER_TryResume();
	}

	override void OnActionRemoved()
	{
		super.OnActionRemoved();
		KKREAPER_TryResume();
	}

	override void Supersede()
	{
		super.Supersede();
		KKREAPER_TryResume();
	}

	protected void KKREAPER_SyncSuspend()
	{
		if (!IsLive())
		{
			KKREAPER_TryResume();
			return;
		}

		if (!m_bKKREAPER_Suspended)
			KKREAPER_TrySuspend();
		else
			KKREAPER_ClearGate.CaptureLate(m_Group);

		// Take cover still owns the route until the squad is handed the
		// point. Advance and Bound keep Reaper combat move off without that
		// route lock, so Reaper can still shoot when engage is not holding him.
		KKREAPER_ClearGate.SetMoveLocked(m_Group, IsTakeCover() && !ReleasedToFight());
	}

	protected void KKREAPER_TrySuspend()
	{
		if (m_bKKREAPER_Suspended || !IsLive())
			return;

		if (KKREAPER_ClearGate.Begin(m_Group))
		{
			m_bKKREAPER_Suspended = true;
			KKREAPER_ClearGate.SetMoveLocked(m_Group, IsTakeCover() && !ReleasedToFight());
		}
	}

	// A restart that keeps this same activity is not a handoff. Reaper stays
	// paused until the order ends.
	protected void KKREAPER_TryResume()
	{
		if (IsLive())
			return;

		KKREAPER_EndSuspend();
	}

	protected void KKREAPER_EndSuspend()
	{
		if (!m_bKKREAPER_Suspended)
			return;

		m_bKKREAPER_Suspended = false;
		KKREAPER_ClearGate.End(m_Group);
	}
}

modded class SCR_AICombatComponent
{
	override void UpdatePerceptionFactor(
		PerceptionComponent perceptionComp,
		SCR_AIThreatSystem threatSystem
	)
	{
		IEntity owner = GetOwner();
		if (KKREAPER_ClearGate.HouseOwnsEntity(owner))
		{
			KK_WriteHousePerception(perceptionComp, threatSystem);
			return;
		}

		if (!KKREAPER_ClearGate.AffectsEntity(owner))
		{
			super.UpdatePerceptionFactor(perceptionComp, threatSystem);
			return;
		}

		// Reaper replaces recognition while threatened and does not call
		// through. The building order keeps Koopky's factor instead.
		if (owner && KK_GarrisonHold.IsIgnoringTargets(owner))
		{
			if (perceptionComp)
				perceptionComp.SetPerceptionFactor(0);

			return;
		}

		if (
			!perceptionComp ||
			!threatSystem ||
			!KK_PerceptionBoost.IsActiveSoldier(owner) ||
			!KK_PerceptionBoost.UseSharpCombat()
		)
		{
			vanilla.UpdatePerceptionFactor(perceptionComp, threatSystem);
			return;
		}

		EAIThreatState threatState = threatSystem.GetState();
		float perceptionFactor = PERCEPTION_FACTOR_SAFE;

		switch (threatState)
		{
			case EAIThreatState.VIGILANT:
				perceptionFactor = PERCEPTION_FACTOR_VIGILANT;
				break;
			case EAIThreatState.ALERTED:
				perceptionFactor = PERCEPTION_FACTOR_ALERTED;
				break;
			case EAIThreatState.THREATENED:
				perceptionFactor = PERCEPTION_FACTOR_ALERTED;
				break;
		}

		perceptionFactor *= m_fEquipmentPerceptionFactor;
		perceptionFactor *= m_fPerceptionFactor;
		perceptionComp.SetPerceptionFactor(perceptionFactor);
	}

	override void EvaluateWeaponAndTarget(
		out bool outWeaponEvent,
		out bool outSelectedTargetChanged,
		out BaseTarget outPrevTarget,
		out BaseTarget outCurrentTarget,
		out bool outRetreatTargetChanged,
		out bool outCompartmentChanged)
	{
		if (KKREAPER_ClearGate.HouseOwnsEntity(GetOwner()))
		{
			KK_EvaluateHouseOrder(
				outWeaponEvent,
				outSelectedTargetChanged,
				outPrevTarget,
				outCurrentTarget,
				outRetreatTargetChanged,
				outCompartmentChanged
			);
			return;
		}

		// A locked Take cover still owns the rifle. Reaper's building
		// launcher switch runs after that pass and would replace it.
		// Advance and Bound leave aim and fire with Reaper when engage
		// is not holding that man.
		if (KKREAPER_ClearGate.MoveLockedEntity(GetOwner()))
		{
			KK_EvaluateHouseOrder(
				outWeaponEvent,
				outSelectedTargetChanged,
				outPrevTarget,
				outCurrentTarget,
				outRetreatTargetChanged,
				outCompartmentChanged
			);
		}
		else
		{
			super.EvaluateWeaponAndTarget(
				outWeaponEvent,
				outSelectedTargetChanged,
				outPrevTarget,
				outCurrentTarget,
				outRetreatTargetChanged,
				outCompartmentChanged
			);
		}

		// Reaper selects the enemy again after Koopky clears him. That
		// selection aims the bound, and the aimed bound will not sprint.
		// The enemy he already had is kept, and put back when the sprint ends.
		// A live engage keeps the man. Clearing him here turns the head
		// onto the step and the next pass turns it back.
		IEntity sprinting = GetOwner();
		if (
			sprinting &&
			(KK_GarrisonHold.IsBoundSprint(sprinting) || KK_GarrisonHold.IsCoverScramble(sprinting)) &&
			!KK_GarrisonHold.EngageOwnsTurn(sprinting)
		)
		{
			KK_GarrisonHold.RememberSprintEnemy(sprinting, m_SelectedTarget);
			KK_ClearTarget();
			m_SelectedTargetVisible = false;
			outCurrentTarget = null;
			outSelectedTargetChanged = false;
			vector lane;
			if (KK_GarrisonHold.IsCoverScramble(sprinting))
			{
				if (KK_GarrisonHold.CoverSprintLook(sprinting, lane))
					m_SelectedTargetDestinationPos = lane;
				else
					m_SelectedTargetDestinationPos = KK_GarrisonHold.LevelAimPoint(sprinting);
			}
			else if (KK_GarrisonHold.GetSprintLook(sprinting, lane))
			{
				m_SelectedTargetDestinationPos = lane;
			}
			else if (KK_GarrisonHold.SprintFacing(sprinting, lane))
			{
				m_SelectedTargetDestinationPos = lane;
			}
			return;
		}

		KK_HoldSprintEnemy(outCurrentTarget);

		// Reaper puts the last-seen point back after Koopky clears it. That
		// point is what keeps the rifle firing along the old direction
		// once the building order has ended.
		if (KK_GarrisonHold.IsFreshOrder(GetOwner()) && KK_DropStaleTarget())
		{
			outCurrentTarget = null;
			outSelectedTargetChanged = false;
		}

		// A cover hold stands against something solid. This order's sight
		// trace hits that cover. Keep a living target the normal attack
		// can still see when Reaper's own pass does not.
		IEntity owner = GetOwner();
		if (owner && KK_GarrisonHold.IsPinned(owner) && KK_GarrisonHold.IsFreshOrder(owner))
		{
			if (m_SelectedTarget && KK_GarrisonHold.IsLivingTarget(m_SelectedTarget))
				KK_GarrisonHold.EndFreshOrder(owner);
		}

		// Reaper writes its own aim after the pass above. Attack engage
		// already has the point, and a second one is the head thrash.
		KKREAPER_KeepEngageAim();
	}

	protected void KKREAPER_KeepEngageAim()
	{
		if (!KK_GarrisonHold.AttackEngageOwnsLook(GetOwner()))
			return;

		vector engageAim;
		if (!KK_GarrisonHold.GetEngageAim(GetOwner(), engageAim))
			return;

		m_SelectedTargetDestinationPos = engageAim;
	}

	// Reaper still sets the bolt-action skill. The perception write on
	// that same check is put back to Koopky's rate while the order owns it.
	override protected void REAPER_CheckManualActionSettings()
	{
		super.REAPER_CheckManualActionSettings();

		IEntity owner = GetOwner();
		if (!KKREAPER_ClearGate.HoldsPerception(owner))
			return;

		if (!m_Perception || !m_Utility)
			return;

		KK_WriteHousePerception(m_Perception, m_Utility.m_ThreatSystem);
	}
}

// The bound runner has to keep the sprint Koopky issued. Reaper aims that
// step at the enemy, and the sprint becomes a sidestep. The look stays on
// the lane from the look node. This keeps the rifle down and the speed on
// sprint.
void KKREAPER_KeepBoundSprint(IEntity soldier)
{
	if (!KK_GarrisonHold.IsBoundSprint(soldier))
		return;

	// Engage owns the head and the rifle. Forcing the sprint here lowers
	// the weapon and the next engage pass raises it again.
	if (KK_GarrisonHold.EngageOwnsTurn(soldier))
		return;

	IEntity body = soldier;
	AIAgent agent = AIAgent.Cast(soldier);
	if (agent)
		body = agent.GetControlledEntity();

	if (!body)
		body = soldier;

	CharacterControllerComponent controller = CharacterControllerComponent.Cast(
		body.FindComponent(CharacterControllerComponent)
	);
	if (controller && (controller.IsWeaponRaised() || controller.IsWeaponADS()))
	{
		controller.SetWeaponADS(false);
		controller.SetWeaponRaised(false);
	}

	AICharacterMovementComponent movement = AICharacterMovementComponent.Cast(
		body.FindComponent(AICharacterMovementComponent)
	);
	if (movement)
		movement.SetMovementTypeWanted(EMovementType.SPRINT);

	SCR_AIUtilityComponent utility = SCR_AIUtilityComponent.Cast(
		body.FindComponent(SCR_AIUtilityComponent)
	);
	if (!utility && agent)
	{
		utility = SCR_AIUtilityComponent.Cast(
			agent.FindComponent(SCR_AIUtilityComponent)
		);
	}

	if (!utility || !utility.m_CombatMoveState)
		return;

	utility.m_CombatMoveState.m_bAimAtTarget = false;
}

// A soldier who has stopped to shoot is pinned. Reaper still aims the move
// that was just cancelled, and that aim turns the stop into a sidestep.
void KKREAPER_HoldPinned(IEntity soldier)
{
	if (!KK_GarrisonHold.IsPinned(soldier))
		return;

	IEntity body = soldier;
	AIAgent agent = AIAgent.Cast(soldier);
	if (agent)
		body = agent.GetControlledEntity();

	if (!body)
		body = soldier;

	AICharacterMovementComponent movement = AICharacterMovementComponent.Cast(
		body.FindComponent(AICharacterMovementComponent)
	);
	if (movement)
		movement.SetMovementTypeWanted(EMovementType.IDLE);

	SCR_AIUtilityComponent utility = SCR_AIUtilityComponent.Cast(
		body.FindComponent(SCR_AIUtilityComponent)
	);
	if (!utility && agent)
	{
		utility = SCR_AIUtilityComponent.Cast(
			agent.FindComponent(SCR_AIUtilityComponent)
		);
	}

	if (!utility || !utility.m_CombatMoveState)
		return;

	utility.m_CombatMoveState.m_bAimAtTarget = false;
}

// Attack engage stops him with a speed cap. Reaper still aims the move
// that was just cancelled, and that aim turns the stop into a sidestep.
// The attack step stays queued. Only the strafe is dropped.
void KKREAPER_HoldEngageStop(IEntity soldier)
{
	if (!KK_GarrisonHold.IsEngageStopped(soldier) || KK_GarrisonHold.IsBoundSprint(soldier))
		return;

	IEntity body = soldier;
	AIAgent agent = AIAgent.Cast(soldier);
	if (agent)
		body = agent.GetControlledEntity();

	if (!body)
		body = soldier;

	CharacterControllerComponent controller = CharacterControllerComponent.Cast(
		body.FindComponent(CharacterControllerComponent)
	);
	if (controller)
		controller.OverrideMaxSpeed(0);

	SCR_AIUtilityComponent utility = SCR_AIUtilityComponent.Cast(
		body.FindComponent(SCR_AIUtilityComponent)
	);
	if (!utility && agent)
	{
		utility = SCR_AIUtilityComponent.Cast(
			agent.FindComponent(SCR_AIUtilityComponent)
		);
	}

	if (!utility || !utility.m_CombatMoveState)
		return;

	if (utility.m_CombatMoveState.IsExecutingRequest())
		utility.m_CombatMoveState.CancelRequest();

	utility.m_CombatMoveState.m_bAimAtTarget = false;
}

// A man walked back to the point keeps that run. Reaper is still on for
// the others, and aiming this step at the enemy turns it into a sidestep.
void KKREAPER_KeepRecall(IEntity soldier)
{
	if (!KK_GarrisonHold.IsRecalled(soldier))
		return;

	IEntity body = soldier;
	AIAgent agent = AIAgent.Cast(soldier);
	if (agent)
		body = agent.GetControlledEntity();

	if (!body)
		body = soldier;

	AICharacterMovementComponent movement = AICharacterMovementComponent.Cast(
		body.FindComponent(AICharacterMovementComponent)
	);
	if (movement)
		movement.SetMovementTypeWanted(EMovementType.RUN);

	SCR_AIUtilityComponent utility = SCR_AIUtilityComponent.Cast(
		body.FindComponent(SCR_AIUtilityComponent)
	);
	if (!utility && agent)
	{
		utility = SCR_AIUtilityComponent.Cast(
			agent.FindComponent(SCR_AIUtilityComponent)
		);
	}

	if (!utility || !utility.m_CombatMoveState)
		return;

	utility.m_CombatMoveState.m_bAimAtTarget = false;
}

modded class SCR_AIMoveIndividuallyBehavior
{
	override float CustomEvaluate()
	{
		float score;
		IEntity body;
		if (m_Utility)
			body = m_Utility.m_OwnerEntity;

		bool sprinting = KK_GarrisonHold.IsBoundSprint(body);
		bool planted = KK_GarrisonHold.IsPinned(body);
		bool recalled = KK_GarrisonHold.IsRecalled(body);
		bool approaching = KK_GarrisonHold.IsCoverApproach(body);
		bool coverMove = KKREAPER_CoverCombatMove(body);
		bool scrambling = KK_GarrisonHold.IsCoverScramble(body);
		bool paused =
			KKREAPER_ClearGate.AffectsEntity(body) ||
			KK_GarrisonHold.IsAttackSearch(body);
		if (m_Utility)
		{
			sprinting = sprinting || KK_GarrisonHold.IsBoundSprint(m_Utility.GetOwner());
			planted = planted || KK_GarrisonHold.IsPinned(m_Utility.GetOwner());
			recalled = recalled || KK_GarrisonHold.IsRecalled(m_Utility.GetOwner());
			approaching = approaching || KK_GarrisonHold.IsCoverApproach(m_Utility.GetOwner());
			coverMove = coverMove || KKREAPER_CoverCombatMove(m_Utility.GetOwner());
			scrambling = scrambling || KK_GarrisonHold.IsCoverScramble(m_Utility.GetOwner());
			paused = paused ||
				KKREAPER_ClearGate.Affects(m_Utility.GetAIAgent()) ||
				KK_GarrisonHold.IsAttackSearch(m_Utility.GetOwner());
		}

		// The whole clear keeps the route score. Reaper drops a high move,
		// and a player command is one, once someone is in sight. That drop
		// is the shuffle, and it starts before the room gun owns the shot.
		bool onHouse =
			KK_GarrisonHold.UseRoomCombat() &&
			(
				KK_GarrisonHold.OrderOwnsBehavior(body) ||
				(m_Utility && KK_GarrisonHold.OrderOwnsBehavior(m_Utility.GetOwner()))
			);
		if (onHouse)
		{
			m_bUseCombatMove = false;
			return vanilla.CustomEvaluate();
		}

		// Reaper raises this move into a strafe. The bound sprint is Koopky's.
		// A planted hold is too, and so is the run back to the point.
		// A paused Attack keeps the route score the same way.
		if (sprinting || planted || recalled || approaching || paused)
			score = vanilla.CustomEvaluate();
		else
			score = super.CustomEvaluate();

		// vanilla skips Koopky, so the combat-move flag has to be set
		// here. The sprint keeps it off. The cover wait and the settle
		// turn it on, or that combat move never runs.
		if (sprinting || scrambling)
			m_bUseCombatMove = false;
		else if (coverMove)
			m_bUseCombatMove = true;
		else if (approaching || paused)
			m_bUseCombatMove = false;

		KKREAPER_KeepBoundSprint(body);
		KKREAPER_HoldPinned(body);
		KKREAPER_KeepRecall(body);
		return score;
	}
}

modded class SCR_AICharacterSetMovementSpeed
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		IEntity body;
		if (owner)
			body = owner.GetControlledEntity();

		ENodeResult result;
		if (KKREAPER_ClearGate.HouseOwns(owner) || KKREAPER_ClearGate.Affects(owner))
			result = vanilla.EOnTaskSimulate(owner, dt);
		else
			result = super.EOnTaskSimulate(owner, dt);

		// Reaper writes RUN onto a combat step after the order. An aimed
		// bound was coming out as a sidestep. Put the sprint back after
		// the tree has accepted the move.
		if (KK_GarrisonHold.IsBoundSprint(body) || KK_GarrisonHold.IsBoundSprint(owner))
		{
			KKREAPER_KeepBoundSprint(body);
			return result;
		}

		if (KK_GarrisonHold.IsRecalled(body) || KK_GarrisonHold.IsRecalled(owner))
		{
			KKREAPER_KeepRecall(body);
			KKREAPER_HoldEngageStop(body);
			KKREAPER_HoldEngageStop(owner);
			return result;
		}

		if (KK_GarrisonHold.IsPinned(body) || KK_GarrisonHold.IsPinned(owner))
			KKREAPER_HoldPinned(body);

		KKREAPER_HoldEngageStop(body);
		KKREAPER_HoldEngageStop(owner);

		// This node is in the move that a take cover jog actually runs.
		// The rifle-up node can belong to a tree Reaper no longer ticks.
		if (
			KK_GarrisonHold.IsMoveFire(body) ||
			KK_GarrisonHold.IsMoveFire(owner) ||
			KK_GarrisonHold.IsRoomFire(body) ||
			KK_GarrisonHold.IsRoomFire(owner)
		)
		{
			SCR_ChimeraAIAgent moving = SCR_ChimeraAIAgent.Cast(owner);
			if (moving)
				KK_GarrisonHold.ApplyMoveFire(moving.m_UtilityComponent);
		}
		else
		{
			IEntity soldier = body;
			if (!soldier)
				soldier = owner;

			KK_GarrisonHold.KeepClearWeaponRaised(soldier);
		}

		return result;
	}
}

modded class SCR_AILookAction
{
	override void LookAt(vector pos, float priority, float duration = 0.8)
	{
		if (KKREAPER_LookOnHouse())
		{
			if (KK_GarrisonHold.IsPathLookWrite())
				vanilla.LookAt(pos, priority, duration);

			return;
		}

		// A look at the enemy, applied and then replaced by the lane, is
		// the turn off the sprint and back. The lane is written by the
		// look node. This call does not take it.
		if (KKREAPER_Sprinting())
			return;

		// Attack engage already wrote its point. Reaper would replace it
		// with its own enemy look and drop the skill offset.
		if (KKREAPER_EngageLookHeld())
			return;

		// Between plants the advance step owns the head. An enemy look
		// here is turned back by that step on the next pass.
		if (KKREAPER_StepOwnsLook())
		{
			if (priority >= 50)
				return;

			vanilla.LookAt(pos, priority, duration);
			return;
		}

		// The walk back still needs a look along the route. Reaper would
		// turn that look toward the enemy.
		if (KKREAPER_Recalled())
		{
			vanilla.LookAt(pos, priority, duration);
			return;
		}

		super.LookAt(pos, priority, duration);
	}

	override void LookAt(IEntity ent, float priority, float duration = 0.8)
	{
		if (KKREAPER_LookOnHouse())
			return;

		// Facing the enemy turns the sprint into a strafe.
		if (KKREAPER_Sprinting() || KKREAPER_Recalled())
			return;

		if (KKREAPER_EngageLookHeld() || KKREAPER_StepOwnsLook())
			return;

		super.LookAt(ent, priority, duration);
	}

	// The behavior tree finishes a look on its own timer and Reaper then
	// aims the head at the enemy. While he is sprinting, that finish is
	// what swings him off the lane and back.
	override void Complete()
	{
		if (KKREAPER_LookOnHouse())
		{
			vanilla.Complete();
			return;
		}

		if (KKREAPER_Sprinting() && m_fPriority >= SCR_AILookAction.PRIO_COMMANDER)
			return;

		if (KKREAPER_EngageLookHeld() || KKREAPER_StepOwnsLook())
			return;

		super.Complete();
	}

	override void MoveLookParametersToNode(
		out bool outCanLook,
		out vector outLookPos,
		out float outLookDuration,
		out bool outCancelLook,
		out bool outRestartLook)
	{
		if (KKREAPER_LookOnHouse())
		{
			vanilla.MoveLookParametersToNode(
				outCanLook,
				outLookPos,
				outLookDuration,
				outCancelLook,
				outRestartLook
			);
			return;
		}

		// Reaper writes its own enemy look in this call. The engage point,
		// skill offset included, is already on the action.
		if (KKREAPER_EngageLookHeld())
		{
			vanilla.MoveLookParametersToNode(
				outCanLook,
				outLookPos,
				outLookDuration,
				outCancelLook,
				outRestartLook
			);
			KKREAPER_HoldEngageLook(
				outCanLook,
				outLookPos,
				outLookDuration,
				outCancelLook,
				outRestartLook
			);
			return;
		}

		// Reaper's own look runs in this call and points him at the enemy.
		// The next pass points him down the lane. That pair of writes is
		// the head thrash. While he is sprinting, this node does not
		// enter Reaper, and the turn is started only once.
		if (KKREAPER_Sprinting())
		{
			vector lane;
			IEntity body;
			if (m_Utility)
				body = m_Utility.m_OwnerEntity;

			// The cover dash looks down the cover line. Dropping the look
			// left the last enemy facing, and that strafe will not sprint.
			bool coverDash =
				KK_GarrisonHold.IsCoverScramble(body) ||
				(m_Utility && KK_GarrisonHold.IsCoverScramble(m_Utility.GetOwner()));
			bool haveLane;
			if (coverDash)
			{
				haveLane = KK_GarrisonHold.CoverSprintLook(body, lane);
				if (!haveLane && m_Utility)
					haveLane = KK_GarrisonHold.CoverSprintLook(m_Utility.GetOwner(), lane);
			}
			else
			{
				haveLane = KK_GarrisonHold.GetSprintLook(body, lane);
				if (!haveLane && m_Utility)
					haveLane = KK_GarrisonHold.GetSprintLook(m_Utility.GetOwner(), lane);
			}

			bool pendingRestart = m_bRestartLook;
			m_bCancelLook = false;
			m_bRestartLook = false;

			if (!haveLane)
			{
				m_bKKLaneHeld = false;
				outCanLook = false;
				outCancelLook = true;
				outRestartLook = false;
				outLookPos = vector.Zero;
				outLookDuration = 0;
				return;
			}

			bool restart = !m_bKKLaneHeld || pendingRestart;
			if (!restart && vector.Distance(m_vPosition, lane) > 3)
				restart = true;
			m_bKKLaneHeld = true;

			outCanLook = true;
			outCancelLook = false;
			outRestartLook = restart;
			outLookPos = lane;
			outLookDuration = 8;
			m_vPosition = lane;
			m_fPriority = SCR_AILookAction.PRIO_COMMANDER;
			m_fDuration = 8;
			return;
		}

		// The step already wrote its point. Reaper's look in this call is
		// the enemy, and the next pass puts the step back.
		if (KKREAPER_StepOwnsLook())
		{
			m_bKKLaneHeld = false;
			vanilla.MoveLookParametersToNode(
				outCanLook,
				outLookPos,
				outLookDuration,
				outCancelLook,
				outRestartLook
			);
			return;
		}

		m_bKKLaneHeld = false;
		super.MoveLookParametersToNode(
			outCanLook,
			outLookPos,
			outLookDuration,
			outCancelLook,
			outRestartLook
		);
	}

	protected bool m_bKKLaneHeld;

	override void Cancel()
	{
		// The cover line is the look. Cancelling it leaves the last enemy
		// facing, and the dash strafes.
		if (m_Utility &&
			(
				KK_GarrisonHold.IsCoverScramble(m_Utility.m_OwnerEntity) ||
				KK_GarrisonHold.IsCoverScramble(m_Utility.GetOwner())
			)
		)
			return;

		if (KKREAPER_EngageLookHeld())
			return;

		// A move start can cancel the look before the route look is stored.
		// The order keeps that look until the step writes it again.
		if (KKREAPER_HoldOrderLook())
			return;

		// The plant look has to come off so the step can take the head.
		// A step look that is already on him stays. Cancelling it is what
		// lets Reaper aim at the man for one pass.
		if (KKREAPER_StepOwnsLook())
		{
			if (m_fPriority < 50 && m_vPosition != vector.Zero)
				return;

			vanilla.Cancel();
			return;
		}

		super.Cancel();
	}

	// The node keeps reporting the engage point. A restart here is Reaper
	// turning the head off that man and back on the next pass.
	protected void KKREAPER_HoldEngageLook(
		out bool outCanLook,
		out vector outLookPos,
		out float outLookDuration,
		out bool outCancelLook,
		out bool outRestartLook)
	{
		vector engageAim;
		IEntity body;
		if (m_Utility)
			body = m_Utility.m_OwnerEntity;

		bool haveAim = KK_GarrisonHold.GetEngageAim(body, engageAim);
		if (!haveAim && m_Utility)
			haveAim = KK_GarrisonHold.GetEngageAim(m_Utility.GetOwner(), engageAim);

		if (!haveAim)
			return;

		outCanLook = true;
		outLookPos = engageAim;
		outLookDuration = 30;
		outCancelLook = false;
		outRestartLook = false;
		m_vPosition = engageAim;
		m_bCancelLook = false;
		m_bRestartLook = false;
	}

	// Attack engage is aiming. A sprint keeps the lane instead.
	protected bool KKREAPER_EngageLookHeld()
	{
		if (!m_Utility)
			return false;

		if (
			KK_GarrisonHold.EngageOwnsTurn(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.EngageOwnsTurn(m_Utility.GetOwner())
		)
			return true;

		if (KKREAPER_Sprinting())
			return false;

		return KK_GarrisonHold.PerceivedFireActive(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.PerceivedFireActive(m_Utility.GetOwner());
	}

	// Advance between plants. The plant and a live shot keep the engage
	// point. A bound sprint keeps the lane in the sprint path.
	protected bool KKREAPER_StepOwnsLook()
	{
		if (!m_Utility || KKREAPER_Sprinting() || KKREAPER_Recalled())
			return false;

		if (KKREAPER_EngageLookHeld())
			return false;

		return KK_GarrisonHold.AttackEngageOwnsLook(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.AttackEngageOwnsLook(m_Utility.GetOwner());
	}

	protected bool KKREAPER_LookOnHouse()
	{
		if (!m_Utility)
			return false;

		return KKREAPER_ClearGate.HouseOwnsEntity(m_Utility.m_OwnerEntity) ||
			KKREAPER_ClearGate.HouseOwnsEntity(m_Utility.GetOwner());
	}

	protected bool KKREAPER_HoldOrderLook()
	{
		if (!m_Utility)
			return false;

		if (KKREAPER_LookOnHouse())
			return true;

		return KKREAPER_ClearGate.Affects(m_Utility.GetAIAgent()) ||
			KKREAPER_ClearGate.MoveLocked(m_Utility.GetAIAgent());
	}

	protected bool KKREAPER_Sprinting()
	{
		if (!m_Utility)
			return false;

		return KK_GarrisonHold.IsBoundSprint(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.IsBoundSprint(m_Utility.GetOwner()) ||
			KK_GarrisonHold.IsCoverScramble(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.IsCoverScramble(m_Utility.GetOwner()) ||
			KK_GarrisonHold.SprintBeforeReload(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.SprintBeforeReload(m_Utility.GetOwner());
	}

	protected bool KKREAPER_Recalled()
	{
		if (!m_Utility)
			return false;

		return KK_GarrisonHold.IsRecalled(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.IsRecalled(m_Utility.GetOwner());
	}
}

// Knowing a target is there, without a sight line, is enough for these to
// walk him back. Reaper calls the base retreat directly, so Koopky's zero
// never lands. A clear keeps the route.
modded class SCR_AIRetreatFromTargetBehavior
{
	override float CustomEvaluate()
	{
		if (KK_GarrisonHold.ClearerPushing(m_Utility))
			return 0;

		return super.CustomEvaluate();
	}
}

modded class SCR_AIRetreatWhileLookAtBehavior
{
	override float CustomEvaluate()
	{
		if (KK_GarrisonHold.ClearerPushing(m_Utility))
			return 0;

		return super.CustomEvaluate();
	}
}

// The attack aims the bound, and the aimed step walks. Reaper scores
// that attack without calling through, so the zero has to land here.
modded class SCR_AIAttackBehavior
{
	override float CustomEvaluate()
	{
		if (!m_Utility)
			return super.CustomEvaluate();

		if (
			KK_GarrisonHold.IsBoundSprint(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.IsBoundSprint(m_Utility.GetOwner()) ||
			KK_GarrisonHold.IsCoverScramble(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.IsCoverScramble(m_Utility.GetOwner())
		)
		{
			m_bUseCombatMove = false;
			return 0;
		}

		// The whole clear, including the walk in from a player command.
		// That command is a high move, and Reaper turns it into a strafe
		// as soon as someone is in sight, before the room gun owns the shot.
		if (
			KK_GarrisonHold.UseRoomCombat() &&
			(
				KK_GarrisonHold.OrderOwnsBehavior(m_Utility.m_OwnerEntity) ||
				KK_GarrisonHold.OrderOwnsBehavior(m_Utility.GetOwner())
			)
		)
		{
			m_bUseCombatMove = false;
			return 0;
		}

		// A locked Take cover walk sits one step under Reaper's high attack.
		// That attack would take the feet. A man planted on his spot can
		// still shoot. The cover wait keeps the attack as well.
		bool onRoute =
			KKREAPER_OnRoute(m_Utility.m_OwnerEntity) ||
			KKREAPER_OnRoute(m_Utility.GetOwner());
		bool coverMove =
			KKREAPER_CoverCombatMove(m_Utility.m_OwnerEntity) ||
			KKREAPER_CoverCombatMove(m_Utility.GetOwner());
		if (onRoute && !coverMove)
		{
			m_bUseCombatMove = false;
			return 0;
		}

		float score = super.CustomEvaluate();

		// Reaper calls the base attack directly, so Koopky's engage stop
		// never clears the strafe. The attack can still shoot.
		// An Attack keeps combat move off unless that wait is the travel.
		bool onAttack =
			KK_GarrisonHold.IsAttackSearch(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.IsAttackSearch(m_Utility.GetOwner()) ||
			KKREAPER_ClearGate.Affects(m_Utility.GetAIAgent());
		if (
			KK_GarrisonHold.IsEngageStopped(m_Utility.m_OwnerEntity) ||
			KK_GarrisonHold.IsEngageStopped(m_Utility.GetOwner()) ||
			(onAttack && !coverMove)
		)
			m_bUseCombatMove = false;
		else if (coverMove)
			m_bUseCombatMove = true;

		return score;
	}
}

// Outermost, so Reaper cannot accept a combat move during the bound or a
// clear inside the building. That request is the walk toward the enemy.
// The sprint, and the clear route, are the order.
modded class SCR_AICombatMoveState
{
	override void ApplyNewRequest(notnull SCR_AICombatMoveRequestBase request)
	{
		if (KK_GarrisonHold.IsSprintMoveLocked(this) || KK_GarrisonHold.IsClearMoveLocked(this))
		{
			request.m_eState = SCR_EAICombatMoveRequestState.CANCELED;
			if (m_Request && m_Request.m_eState == SCR_EAICombatMoveRequestState.EXECUTING)
				m_Request.m_eState = SCR_EAICombatMoveRequestState.CANCELED;

			m_Request = null;
			m_bAimAtTarget = false;
			return;
		}

		super.ApplyNewRequest(request);
	}

	override void EnableAiming(bool enable)
	{
		if (
			enable &&
			(
				KK_GarrisonHold.IsSprintMoveLocked(this) ||
				KK_GarrisonHold.IsClearMoveLocked(this)
			)
		)
		{
			m_bAimAtTarget = false;
			return;
		}

		super.EnableAiming(enable);
	}
}

// The bound, the walk back, and a locked Take cover wait are still the
// order's move. A man planted on his spot is not: he is there to shoot.
bool KKREAPER_OnRoute(IEntity soldier)
{
	if (!soldier)
		return false;

	if (KK_GarrisonHold.IsBoundSprint(soldier) || KK_GarrisonHold.IsRecalled(soldier))
		return true;

	if (!KKREAPER_ClearGate.MoveLockedEntity(soldier))
		return false;

	return !KK_GarrisonHold.IsPinned(soldier);
}

// Cover approach with the sprint off. That is the path wait, the settle
// onto the spot, and a barrel backoff. The sprint itself is not this.
bool KKREAPER_CoverCombatMove(IEntity soldier)
{
	if (!soldier)
		return false;

	if (KK_GarrisonHold.IsCoverScramble(soldier))
		return false;

	return KK_GarrisonHold.IsCoverApproach(soldier) ||
		KK_GarrisonHold.IsCoverSnap(soldier);
}

// A clear, an attack, or a room shot still wants the rifle up. A reload,
// an empty gun, a bash, and a sprint are not in this, so those lowers still run.
bool KKREAPER_RifleStaysUp(IEntity soldier, IEntity other)
{
	return KKREAPER_OneRifleStaysUp(soldier) || KKREAPER_OneRifleStaysUp(other);
}

bool KKREAPER_OneRifleStaysUp(IEntity soldier)
{
	return KK_GarrisonHold.ClearWeaponStaysUp(soldier) ||
		KK_GarrisonHold.AttackWeaponStaysUp(soldier) ||
		KK_GarrisonHold.CombatOwnsWeapon(soldier);
}

// Reaper drops the rifle whenever the fire tree has no shot. That drop is
// the lower-and-raise, and the next raise cuts the step off. vanilla skips
// the drop. super is Reaper, and the drop is in there.
modded class SCR_AIUpdateTargetAttackData
{
	override int ResolveFireTree(
		BaseTarget target,
		bool visible,
		bool weaponReady,
		out float fireRate)
	{
		IEntity body;
		if (m_CharacterController)
			body = m_CharacterController.GetOwner();

		IEntity utilityBody;
		IEntity utilityOwner;
		if (m_UtilityComponent)
		{
			utilityBody = m_UtilityComponent.m_OwnerEntity;
			utilityOwner = m_UtilityComponent.GetOwner();
		}

		if (KKREAPER_RifleStaysUp(body, utilityBody) || KKREAPER_RifleStaysUp(utilityOwner, null))
			return vanilla.ResolveFireTree(target, visible, weaponReady, fireRate);

		return super.ResolveFireTree(target, visible, weaponReady, fireRate);
	}
}

modded class SCR_AISetWeaponRaised
{
	override ENodeResult EOnTaskSimulate(AIAgent owner, float dt)
	{
		IEntity body;
		if (owner)
			body = owner.GetControlledEntity();

		if (KK_GarrisonHold.IsBoundSprint(body) || KK_GarrisonHold.IsBoundSprint(owner))
		{
			if (body)
			{
				CharacterControllerComponent controller =
					CharacterControllerComponent.Cast(
						body.FindComponent(CharacterControllerComponent)
					);

				// Sending the lower again restarts it and cuts the step off.
				if (controller && (controller.IsWeaponRaised() || controller.IsWeaponADS()))
				{
					controller.SetWeaponADS(false);
					controller.SetWeaponRaised(false);
				}
			}

			return ENodeResult.SUCCESS;
		}

		IEntity soldier = body;
		if (!soldier)
			soldier = owner;

		if (KK_GarrisonHold.IsIgnoringTargets(body) || KK_GarrisonHold.IsIgnoringTargets(owner))
		{
			if (body)
			{
				CharacterControllerComponent controller =
					CharacterControllerComponent.Cast(
						body.FindComponent(CharacterControllerComponent)
					);

				if (controller)
					controller.SetWeaponRaised(false);
			}

			return ENodeResult.SUCCESS;
		}

		// Call the shot here. super reaches Reaper's node when that addon
		// loads after Koopky, and that node does not run Koopky's trigger.
		if (KK_GarrisonHold.OwnsShot(body) || KK_GarrisonHold.OwnsShot(owner))
		{
			SCR_ChimeraAIAgent roomSoldier = SCR_ChimeraAIAgent.Cast(owner);
			if (roomSoldier)
				KK_GarrisonHold.ApplyRoomShot(roomSoldier.m_UtilityComponent);

			KK_GarrisonHold.KeepClearWeaponRaised(soldier);
			return ENodeResult.SUCCESS;
		}

		if (
			KK_GarrisonHold.IsMoveFire(body) ||
			KK_GarrisonHold.IsMoveFire(owner) ||
			KK_GarrisonHold.IsRoomFire(body) ||
			KK_GarrisonHold.IsRoomFire(owner)
		)
		{
			SCR_ChimeraAIAgent firing = SCR_ChimeraAIAgent.Cast(owner);
			if (firing)
				KK_GarrisonHold.ApplyMoveFire(firing.m_UtilityComponent);

			return ENodeResult.SUCCESS;
		}

		if (KK_GarrisonHold.IsQuietReload(body) || KK_GarrisonHold.IsQuietReload(owner))
			return ENodeResult.SUCCESS;

		if (
			KK_GarrisonHold.SprintBeforeReload(body) ||
			KK_GarrisonHold.SprintBeforeReload(owner) ||
			KK_GarrisonHold.IsReloadBashing(body) ||
			KK_GarrisonHold.IsReloadBashing(owner)
		)
		{
			KK_GarrisonHold.LowerForReloadSprint(owner);
			return ENodeResult.SUCCESS;
		}

		if (KK_GarrisonHold.KeepClearWeaponRaised(soldier))
			return ENodeResult.SUCCESS;

		if (KKREAPER_ClearGate.HouseOwns(owner))
			return vanilla.EOnTaskSimulate(owner, dt);

		return super.EOnTaskSimulate(owner, dt);
	}
}
