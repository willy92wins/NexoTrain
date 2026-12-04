// Client pose measurement (config poseDiag). Off by default. Every second it writes, for each piece within
// 300 m, the biggest step between two frames, the biggest difference to the pose of the clock and the height
// of both bogies over the rail. Around each change of mode it also writes 90 raw frames of the nearest piece.
class NT_PoseDiagPiece
{
	vector lastPos = vector.Zero;
	bool hasLast = false;
	int frames = 0;
	int moved = 0;
	int bigSteps = 0;
	float maxStep = 0.0;
	float maxEngine = 0.0;
	float maxErr = 0.0;
	float frontMin = 999.0;
	float frontMax = -999.0;
	float rearMin = 999.0;
	float rearMax = -999.0;
	float slope = 0.0;

	void Clear()
	{
		frames = 0;
		moved = 0;
		bigSteps = 0;
		maxStep = 0.0;
		maxEngine = 0.0;
		maxErr = 0.0;
		frontMin = 999.0;
		frontMax = -999.0;
		rearMin = 999.0;
		rearMax = -999.0;
	}
}

class NT_PoseDiag
{
	ref array<ref NT_PoseDiagPiece> m_Pieces = new array<ref NT_PoseDiagPiece>;
	ref array<string> m_Raw = new array<string>;
	int m_WindowT0 = 0;
	int m_ModeT0 = 0;
	int m_RawLeft = 0;
	int m_WindowFrames = 0;
	float m_MaxSlice = 0.0;
	float m_CostMs = 0.0;
	float m_CostSumMs = 0.0;
	float m_EvalSumMs = 0.0;
	float m_CrateErr = 0.0;
	int m_CostT0 = 0;
	string m_Path = "$profile:NexoTrain/posediag.jsonl";

	void NT_PoseDiag()
	{
		int i = 0;
		for (i = 0; i < 16; i++)
			m_Pieces.Insert(new NT_PoseDiagPiece);
		MakeDirectory("$profile:NexoTrain");
		Write("{\"type\":\"start\",\"poseDiag\":" + NT_Config.PoseDiag().ToString() + "}");
		Print("[NT] POSEDIAG on mode=" + NT_Config.PoseDiag().ToString());
	}

	void Write(string line)
	{
		FileHandle handle = OpenFile(m_Path, FileMode.APPEND);
		if (handle == 0)
			return;
		FPrintln(handle, line);
		CloseFile(handle);
	}

	static string V(vector v)
	{
		return "[" + v[0].ToString() + "," + v[1].ToString() + "," + v[2].ToString() + "]";
	}

	// Did the engine move a piece since the end of our last frame?
	void BeforeFrame()
	{
		int i = 0;
		for (i = 0; i < NT_Car_Base.NT_KnownPieceCount(); i++)
		{
			NT_Car_Base car = NT_Car_Base.NT_KnownPieceAt(i);
			if (!car || car.m_NT_T0 == 0 || car.m_NT_PieceIndex < 0 || car.m_NT_PieceIndex >= m_Pieces.Count())
				continue;
			NT_PoseDiagPiece data = m_Pieces.Get(car.m_NT_PieceIndex);
			if (!data.hasLast)
				continue;
			float engineStep = vector.Distance(car.GetPosition(), data.lastPos);
			if (engineStep > data.maxEngine)
				data.maxEngine = engineStep;
		}
		m_CostT0 = TickCount(0);
	}

	void AfterFrame(float timeslice)
	{
		float cost = TickCount(m_CostT0) * 0.0001;
		if (cost > m_CostMs)
			m_CostMs = cost;
		m_CostSumMs = m_CostSumMs + cost;
		Man player = GetGame().GetPlayer();
		if (!player)
			return;
		int nowMs = GetGame().GetTime();
		m_WindowFrames = m_WindowFrames + 1;
		if (timeslice > m_MaxSlice)
			m_MaxSlice = timeslice;
		MeasureCrate();
		int nearest = -1;
		float nearestDist = 300.0;
		int i = 0;
		for (i = 0; i < NT_Car_Base.NT_KnownPieceCount(); i++)
		{
			NT_Car_Base car = NT_Car_Base.NT_KnownPieceAt(i);
			if (!car || car.m_NT_T0 == 0 || car.m_NT_PieceIndex < 0 || car.m_NT_PieceIndex >= m_Pieces.Count())
				continue;
			NT_PoseDiagPiece data = m_Pieces.Get(car.m_NT_PieceIndex);
			vector pos = car.GetPosition();
			float dist = vector.Distance(pos, player.GetPosition());
			if (dist > 300.0)
			{
				data.hasLast = false;
				continue;
			}
			if (dist < nearestDist)
			{
				nearestDist = dist;
				nearest = car.m_NT_PieceIndex;
			}
			float step = 0.0;
			if (data.hasLast)
			{
				step = vector.Distance(pos, data.lastPos);
				data.frames = data.frames + 1;
				if (step > 0.001)
					data.moved = data.moved + 1;
				if (step > 0.5)
					data.bigSteps = data.bigSteps + 1;
				if (step > data.maxStep)
					data.maxStep = step;
			}
			data.lastPos = pos;
			data.hasLast = true;
			vector ideal = vector.Zero;
			float yawRad = 0.0;
			float pitchRad = 0.0;
			int evalT0 = TickCount(0);
			bool evalOk = car.NT_ClientEvalPose(nowMs, ideal, yawRad, pitchRad);
			m_EvalSumMs = m_EvalSumMs + TickCount(evalT0) * 0.0001;
			if (!evalOk)
				continue;
			float err = vector.Distance(pos, ideal);
			if (err > data.maxErr)
				data.maxErr = err;
			// Height of the model over the rail at both bogies, compared with the piece centre: 0 when it lies along the rail.
			vector bogieF = NT_Car_Base.s_NT_ClientPose.m_LastBogieFront;
			vector bogieR = NT_Car_Base.s_NT_ClientPose.m_LastBogieRear;
			if (NT_Car_Base.s_NT_ClientPose.m_LastFacingFlip)
			{
				bogieF = NT_Car_Base.s_NT_ClientPose.m_LastBogieRear;
				bogieR = NT_Car_Base.s_NT_ClientPose.m_LastBogieFront;
			}
			float half = vector.Distance(bogieF, bogieR) * 0.5;
			vector axis = car.GetTransformAxis(2);
			vector mid = (bogieF + bogieR) * 0.5;
			float frontErr = (axis[1] * half) - (bogieF[1] - mid[1]);
			float rearErr = (-axis[1] * half) - (bogieR[1] - mid[1]);
			if (frontErr < data.frontMin)
				data.frontMin = frontErr;
			if (frontErr > data.frontMax)
				data.frontMax = frontErr;
			if (rearErr < data.rearMin)
				data.rearMin = rearErr;
			if (rearErr > data.rearMax)
				data.rearMax = rearErr;
			if (half > 0.1)
				data.slope = (bogieF[1] - bogieR[1]) / (half * 2.0);
			if (m_RawLeft > 0 && nearest == car.m_NT_PieceIndex && m_Raw.Count() < 900)
			{
				string raw = "{\"type\":\"raw\",\"mode\":" + NT_Car_Base.s_NT_DiagMode.ToString() + ",\"t\":" + nowMs.ToString();
				raw = raw + ",\"piece\":" + car.m_NT_PieceIndex.ToString() + ",\"slice\":" + timeslice.ToString();
				raw = raw + ",\"step\":" + step.ToString() + ",\"err\":" + err.ToString() + ",\"pos\":" + V(pos);
				raw = raw + ",\"axis\":" + V(axis) + ",\"want\":" + V(NT_Car_Base.s_NT_ClientPose.m_LastDir);
				raw = raw + ",\"ypr\":" + V(car.GetOrientation()) + ",\"net\":" + car.NT_ComputedCount().ToString() + "}";
				m_Raw.Insert(raw);
			}
		}
		if (m_RawLeft > 0)
			m_RawLeft = m_RawLeft - 1;
		if (m_WindowT0 == 0)
			m_WindowT0 = nowMs;
		if (nowMs - m_WindowT0 >= 1000)
			CloseWindow(nowMs, player.GetPosition());
		NextMode(nowMs);
	}

	// Distance from the crate to its place on the deck of the wagon.
	void MeasureCrate()
	{
		NT_LockedCrate crate = NT_LockedCrate.s_NT_ClientCrate;
		if (!crate)
			return;
		NT_Car_Base flat = NT_Car_Base.NT_KnownPieceByIndex(crate.m_NT_CarPiece);
		if (!flat)
			return;
		float err = vector.Distance(crate.GetPosition(), flat.ModelToWorld(Vector(0, 0.824, 0)));
		if (err > m_CrateErr)
			m_CrateErr = err;
	}

	// Lowest point of the wheels under the origin of the model, from the meshes.
	static float WheelDepth(string className)
	{
		if (className.IndexOf("WagonBox") >= 0)
			return 1.5875;
		if (className.IndexOf("WagonFlat") >= 0)
			return 0.383;
		if (className.IndexOf("WagonTanker") >= 0)
			return 1.762;
		if (className.IndexOf("742Red") >= 0)
			return 2.147;
		return 2.166;
	}

	// Height of the head of the rail at one side of the car, minus the height of the wheel there. 99: no rail found.
	// The head is narrow, so there are five rays across it and the highest hit counts.
	static string RailText(NT_Car_Base car, float depth, float side, float z)
	{
		float best = 99.0;
		string model = "none";
		int j = 0;
		for (j = 0; j < 5; j++)
		{
			vector wheel = car.ModelToWorld(Vector(side * (0.66 + j * 0.03), -depth, z));
			RaycastRVParams params = new RaycastRVParams(wheel + Vector(0, 2.5, 0), wheel - Vector(0, 2.0, 0), car);
			params.flags = CollisionFlags.ALLOBJECTS;
			params.type = ObjIntersectFire;
			params.sorted = true;
			array<ref RaycastRVResult> results = new array<ref RaycastRVResult>;
			if (!DayZPhysics.RaycastRVProxy(params, results))
				continue;
			int i = 0;
			for (i = 0; i < results.Count(); i++)
			{
				RaycastRVResult hit = results.Get(i);
				if (!hit || !hit.obj)
					continue;
				string shape = hit.obj.GetShapeName();
				shape.ToLower();
				if (shape.IndexOf("rail_track") < 0 && shape.IndexOf("rail_bridge") < 0)
					continue;
				float dy = hit.pos[1] - wheel[1];
				// The fire geometry of this bridge is 0.122 m lower than the rail that is drawn.
				if (shape.IndexOf("rail_bridge_40") >= 0)
					dy = dy + 0.122;
				if (best > 90.0 || dy > best)
				{
					best = dy;
					model = shape.Substring(shape.IndexOf("rail_"), shape.Length() - shape.IndexOf("rail_"));
				}
			}
		}
		return "[" + best.ToString() + ",@" + model + "@]";
	}

	// Independent of the route: the wheels of the model as it is drawn, against the rails of the map, at both
	// ends and both sides. Order: front right, front left, rear right, rear left.
	void WriteGround(NT_Car_Base car)
	{
		NT_ConsistPieceDef def = NT_Car_Base.s_NT_ClientConsist.Piece(car.m_NT_PieceIndex);
		if (!def)
			return;
		float depth = WheelDepth(car.GetType());
		string line = "{@type@:@ground@,@mode@:" + NT_Car_Base.s_NT_DiagMode.ToString() + ",@p@:" + car.m_NT_PieceIndex.ToString();
		line = line + ",@class@:@" + car.GetType() + "@,@pos@:" + V(car.GetPosition()) + ",@axis@:" + V(car.GetTransformAxis(2)) + ",@rail@:[";
		line = line + RailText(car, depth, 1.0, def.bogieHalf_m) + "," + RailText(car, depth, -1.0, def.bogieHalf_m) + ",";
		line = line + RailText(car, depth, 1.0, -def.bogieHalf_m) + "," + RailText(car, depth, -1.0, -def.bogieHalf_m) + "]}";
		line.Replace("@", "\"");
		Write(line);
	}

	void CloseWindow(int nowMs, vector playerPos)
	{
		int i = 0;
		string list = "";
		for (i = 0; i < m_Pieces.Count(); i++)
		{
			NT_PoseDiagPiece data = m_Pieces.Get(i);
			if (data.frames <= 0)
			{
				data.Clear();
				continue;
			}
			if (list != "")
				list = list + ",";
			list = list + "{\"p\":" + i.ToString() + ",\"frames\":" + data.frames.ToString() + ",\"moved\":" + data.moved.ToString();
			list = list + ",\"big\":" + data.bigSteps.ToString() + ",\"maxStep\":" + data.maxStep.ToString();
			list = list + ",\"engine\":" + data.maxEngine.ToString() + ",\"err\":" + data.maxErr.ToString();
			list = list + ",\"front\":[" + data.frontMin.ToString() + "," + data.frontMax.ToString() + "]";
			list = list + ",\"rear\":[" + data.rearMin.ToString() + "," + data.rearMax.ToString() + "]";
			list = list + ",\"slope\":" + data.slope.ToString() + "}";
			data.Clear();
		}
		string line = "{\"type\":\"win\",\"mode\":" + NT_Car_Base.s_NT_DiagMode.ToString() + ",\"t\":" + nowMs.ToString();
		line = line + ",\"frames\":" + m_WindowFrames.ToString() + ",\"maxSlice\":" + m_MaxSlice.ToString();
		float frames = m_WindowFrames;
		if (frames < 1.0)
			frames = 1.0;
		line = line + ",\"costAvgMs\":" + (m_CostSumMs / frames).ToString() + ",\"evalAvgMs\":" + (m_EvalSumMs / frames).ToString();
		line = line + ",\"crateErr\":" + m_CrateErr.ToString();
		line = line + ",\"costMaxMs\":" + m_CostMs.ToString() + ",\"rtt\":" + NT_Car_Base.NT_ClientClock().LastRtt().ToString();
		line = line + ",\"player\":" + V(playerPos) + ",\"pieces\":[" + list + "]}";
		Write(line);
		for (i = 0; i < NT_Car_Base.NT_KnownPieceCount(); i++)
		{
			NT_Car_Base car = NT_Car_Base.NT_KnownPieceAt(i);
			if (car && car.m_NT_T0 != 0 && vector.Distance(car.GetPosition(), playerPos) < 100.0)
				WriteGround(car);
		}
		m_WindowT0 = nowMs;
		m_WindowFrames = 0;
		m_MaxSlice = 0.0;
		m_CostMs = 0.0;
		m_CostSumMs = 0.0;
		m_EvalSumMs = 0.0;
		m_CrateErr = 0.0;
		for (i = 0; i < m_Raw.Count(); i++)
			Write(m_Raw.Get(i));
		m_Raw.Clear();
	}

	void NextMode(int nowMs)
	{
		if (m_ModeT0 == 0)
			m_ModeT0 = nowMs;
		if (nowMs - m_ModeT0 < 20000)
			return;
		m_ModeT0 = nowMs;
		m_RawLeft = 90;
		if (NT_Config.PoseDiag() < 2)
			return;
		NT_Car_Base.s_NT_DiagMode = (NT_Car_Base.s_NT_DiagMode + 1) % 3;
	}
}
