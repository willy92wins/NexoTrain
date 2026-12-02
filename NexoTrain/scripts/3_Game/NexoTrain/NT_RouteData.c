// NexoTrain route file format. Contract v1.1 section 1.
class NT_Consist
{
	float length_m = 100.0;
}
class NT_Polyline
{
	string id = "";
	ref array<ref array<float>> samples = new array<ref array<float>>;
}
class NT_Leg
{
	string poly = "";
	float from = 0.0;
	float to = 0.0;
	float tail = 0.0;
}
class NT_Station
{
	string name = "";
	string poly = "";
	float s = 0.0;
	float dwell = 45.0;
	bool stop = true;
	bool alight = true;
}
class NT_OverrideEntry
{
	string kind = "";
	ref array<float> at = new array<float>;
	float deg = 0.0;
	string reason = "";
}
class NT_RouteData
{
	string schema = "";
	string world = "";
	string routeId = "";
	int rev = 1;
	ref NT_Consist consist = new NT_Consist;
	ref array<ref NT_Polyline> polylines = new array<ref NT_Polyline>;
	ref array<ref NT_Leg> legs = new array<ref NT_Leg>;
	ref array<ref NT_Station> stations = new array<ref NT_Station>;
	ref array<ref NT_OverrideEntry> overrides = new array<ref NT_OverrideEntry>;
}
