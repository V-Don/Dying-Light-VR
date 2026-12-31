// The Dying Light VR props: a tube monitor. The game's misc_objects_monitor.chs: it bursts once and stays, with its cracked skin.
// LARGE, as the game's flat TVs: it stays after the hit, so it must land on enemies and people. SMALL goes through them.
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
		DeathFx("pc_monitor_explosion_sequence.fx");
		DeathSkinPostfix("broken");
		DeathSound("destroyable_tv_led_XX.wav");
		AggroSoundType("DESTROYABLE_SMALL");
	}
}
