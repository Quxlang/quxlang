/** Each thread starts with its own aligned copy of the initialized integer. */
_Thread_local int marker __attribute__((aligned(32))) = 23;

/** A versioned reference selects the original implementation. */
int original_revision(void)
{
    return 1;
}

/** An unversioned reference selects the default implementation. */
int current_revision(void)
{
    return 2;
}

__asm__(".symver original_revision,revision@STATE_1.0");
__asm__(".symver current_revision,revision@@STATE_2.0");
