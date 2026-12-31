// The Dying Light VR props: an old television. As the game's misc_objects_monitor.chs, but it has no cracked skin: "Default" is its dark screen, the
// way the game's int_fan.chs keeps a broken fan. Without DeathSkinPostfix a destroyed object disappears (chunk_objects_syntax.def). LARGE: see dlvr_monitor.chs.
import "chunk_objects_syntax.def"

sub main()
{
	Physics()
	{
		Density(PLASTIC_BOX_DENSITY);
		CollisionsType(LARGE);
		WakeUpPhysicsThreshold(0.0);
		EnablePhysicsThreshold(0.0);
	}

	Destroyable()
	{
		Health(5.0);
		TakeDamageThreshold(5.0);
		DeathFx("tv_explosion_sequence.fx");
		DeathSkinPostfix("Default");
		DeathSound("destroyable_tv_led_XX.wav");
		AggroSoundType("DESTROYABLE_SMALL");
	}
}
