// The Dying Light VR props: a clay pot with a plant. The game's destroyable_pottery.chs with the sound of a breaking ceramic vase; it is picked
// up, thrown, and breaks once. The enemies near it hear it (10 m by this preset; the VR mod tells a thrown one 25 m).
import "chunk_objects_syntax.def"

sub main()
{
	Physics()
	{
		Density(BOTTLE_EMPTY_DENSITY);
		CollisionsType(SMALL);
		PhysicsVolumeType(FROM_MESH_HELPERS);
	}

	Destroyable()
	{
		Health(10.0);
		TakeDamageThreshold(10.0);
		DeathFx("big_pottery_destruct_sequence.fx");
		DeathSound("destroyable_ceramic_wase_XX.wav");
		AggroSoundType("DESTROYABLE_SMALL");
	}
}
