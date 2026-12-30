class CfgPatches
{
	class NexoTrain
	{
		units[] = {};
		weapons[] = {};
		requiredVersion = 0.1;
		requiredAddons[] = {"DZ_Data", "DZ_Scripts", "DZ_Structures_Wrecks", "DZ_Gear_Containers"};
	};
};
class CfgSlots
{
	class Slot_NT_Store
	{
		name = "NT_Store";
		displayName = "$STR_NT_STORE_SLOT";
		ghostIcon = "set:dayz_inventory image:missing";
	};
};
class CfgVehicles
{
	class HouseNoDestruct;
	class Container_Base;
	class GunCase_Black;
	class NT_Car_Base : HouseNoDestruct
	{
		scope = 0;
		model = "\DZ\structures\Wrecks\Trains\Train_742_Blue.p3d";
	};
	class NT_Car_742Blue : NT_Car_Base
	{
		scope = 2;
		model = "\DZ\structures\Wrecks\Trains\Train_742_Blue.p3d";
	};
	class NT_Car_742Red : NT_Car_Base
	{
		scope = 2;
		model = "\DZ\structures\Wrecks\Trains\Train_742_Red.p3d";
	};
	class NT_Car_WagonBox : NT_Car_Base
	{
		scope = 2;
		model = "\DZ\structures\Wrecks\Trains\Train_Wagon_Box.p3d";
		attachments[] = {"NT_Store"};
	};
	class NT_Car_WagonFlat : NT_Car_Base
	{
		scope = 2;
		model = "\DZ\structures\Wrecks\Trains\Train_Wagon_Flat.p3d";
		attachments[] = {"NT_Store"};
	};
	class NT_Car_WagonTanker : NT_Car_Base
	{
		scope = 2;
		model = "\DZ\structures\Wrecks\Trains\Train_Wagon_Tanker.p3d";
		attachments[] = {"NT_Store"};
	};
	class NT_CargoStore : Container_Base
	{
		scope = 2;
		displayName = "$STR_NT_CARGO_NAME";
		descriptionShort = "$STR_NT_CARGO_DESC";
		model = "\DZ\gear\containers\Protector_Case.p3d";
		inventorySlot[] = {"NT_Store"};
		itemsCargoSize[] = {10, 10};
		itemSize[] = {5, 5};
		weight = 1000;
		allowOwnedCargoManipulation = 1;
	};
	class NT_LockedCrate : GunCase_Black
	{
		scope = 2;
		displayName = "$STR_NT_CRATE_NAME";
		descriptionShort = "$STR_NT_CRATE_DESC";
	};
	class NT_LootDepot : HouseNoDestruct
	{
		scope = 2;
		displayName = "$STR_NT_DEPOT_NAME";
		descriptionShort = "$STR_NT_DEPOT_DESC";
		model = "\DZ\gear\containers\Protector_Case.p3d";
	};
	class NT_Car_742Blue_FFB : NT_Car_742Blue
	{
		scope = 2;
		forceFarBubble = 1;
	};
	class NT_Car_WagonFlat_FFB : NT_Car_WagonFlat
	{
		scope = 2;
		forceFarBubble = 1;
	};
};
class CfgMods
{
	class NexoTrain
	{
		dir = "NexoTrain";
		picture = "";
		action = "";
		hideName = 0;
		hidePicture = 1;
		name = "NexoTrain";
		credits = "";
		author = "";
		authorID = "0";
		version = "0.3.0";
		extra = 0;
		type = "mod";
		dependencies[] = {"Game", "World", "Mission"};
		class defs
		{
			class gameScriptModule
			{
				value = "";
				files[] = {"NexoTrain/scripts/3_Game/NexoTrain"};
			};
			class worldScriptModule
			{
				value = "";
				files[] = {"NexoTrain/scripts/4_World/NexoTrain"};
			};
			class missionScriptModule
			{
				value = "";
				files[] = {"NexoTrain/scripts/5_Mission/NexoTrain"};
			};
		};
	};
};
