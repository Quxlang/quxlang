#define _GNU_SOURCE

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <regex.h>
#include <setjmp.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wchar.h>

extern int __cxa_thread_atexit_impl(void (*destructor)(void *), void *argument, void *object);
extern void *__dso_handle;
extern _Thread_local int marker;
extern int optional_symbol(void) __attribute__((weak));
extern int revision(void);
extern int previous_revision(void);
__asm__(".symver previous_revision,revision@STATE_1.0");

static int initial = 42;
static _Thread_local int *volatile pointer = &initial;
static _Thread_local volatile int value = 17;
static _Thread_local volatile int local_counter;
static pthread_mutex_t mutex = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static pthread_cond_t condition = PTHREAD_COND_INITIALIZER;
static pthread_key_t key;
static int ready;
static int cleanups;
static int cleanup_order;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static int initializations;
static pthread_rwlock_t shared = PTHREAD_RWLOCK_INITIALIZER;
static pthread_barrier_t barrier;
static int worker_arrivals[2];
static int starts;
static unsigned *finalized;

/** The zero-initialized counter records how often the constructor ran. */
__attribute__((constructor, visibility("hidden")))
void initialize_client(int count, char **arguments, char **environment)
{
    if (count == 3 && arguments[0] != NULL && arguments[count] == NULL && environment != NULL)
    {
        ++starts;
    }
}

/** The host checks this counter after the loader goes out of scope. */
__attribute__((destructor, visibility("hidden")))
void finalize_client(void)
{
    if (finalized != NULL)
    {
        ++*finalized;
    }
}

/** The callbacks record their order relative to the pthread key destructor. */
__attribute__((visibility("hidden")))
void record_destructor(void *argument)
{
    cleanup_order = cleanup_order * 10 + *(int *)argument;
}

/** Both callers of pthread_once must observe the initialized value. */
__attribute__((visibility("hidden")))
void count_initializations(void)
{
    ++initializations;
}

/** The key owns the worker's allocation until thread exit. */
__attribute__((visibility("hidden")))
void release_worker_allocation(void *allocation)
{
    cleanup_order = cleanup_order * 10 + 3;
    ++cleanups;
    free(allocation);
}

/** The worker checks local and imported TLS while the parent waits. */
__attribute__((visibility("hidden")))
void *check_worker_storage(void *argument)
{
    pthread_mutex_lock(&mutex);
    int valid = value == 17 && marker == 23 && pointer == &initial && *pointer == 42 && local_counter == 0;
    value = 19;
    marker = 27;
    ++local_counter;
    errno = ERANGE;
    void *allocation = malloc(4);
    if (allocation == NULL || pthread_setspecific(key, allocation) != 0)
    {
        free(allocation);
        valid = 0;
    }
    if (pthread_getspecific(key) != allocation)
    {
        valid = 0;
    }
    static int first = 1;
    static int second = 2;
    if (__cxa_thread_atexit_impl(record_destructor, &first, __dso_handle) != 0 ||
        __cxa_thread_atexit_impl(record_destructor, &second, __dso_handle) != 0)
    {
        valid = 0;
    }
    ready = 1;
    pthread_cond_signal(&condition);
    pthread_mutex_unlock(&mutex);
    if (pthread_once(&once, count_initializations) != 0 || initializations != 1 ||
        pthread_rwlock_rdlock(&shared) != 0 || pthread_rwlock_unlock(&shared) != 0 ||
        pthread_rwlock_trywrlock(&shared) != EBUSY)
    {
        valid = 0;
    }
    worker_arrivals[0] = pthread_barrier_wait(&barrier);
    worker_arrivals[1] = pthread_barrier_wait(&barrier);
    return valid ? argument : NULL;
}

/** An application mask excludes both real-time signals reserved by glibc. */
__attribute__((visibility("hidden")))
int check_signal_mask(void)
{
    sigset_t mask;
    sigset_t previous;
    if (sigfillset(&mask) != 0 || pthread_sigmask(SIG_BLOCK, &mask, &previous) != 0)
    {
        return 23;
    }
    sigset_t observed;
    if (sigprocmask(SIG_SETMASK, &previous, &observed) != 0)
    {
        return 24;
    }
    uint64_t bits;
    memcpy(&bits, &observed, sizeof(bits));
    if ((bits & (UINT64_C(1) << (SIGUSR1 - 1))) == 0 || (bits & (UINT64_C(3) << 31)) != 0)
    {
        return 24;
    }
    return 0;
}

/** The driver reads file descriptors and changes the protection of its own pages. */
__attribute__((visibility("hidden")))
int check_mappings(void)
{
    int descriptor = open64("/dev/zero", O_RDONLY);
    unsigned char value = 1;
    if (descriptor < 0 || read(descriptor, &value, 1) != 1 || value != 0 ||
        pread64(descriptor, &value, 1, 0) != 1 || close(descriptor) != 0)
    {
        return 25;
    }
    size_t size = getpagesize();
    unsigned char *page = mmap64(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED || page[0] != 0)
    {
        return 26;
    }
    page[0] = 27;
    if (posix_madvise(page, size, POSIX_MADV_DONTNEED) != 0 || mprotect(page, size, PROT_READ) != 0 ||
        page[0] != 27 || munmap(page, size) != 0)
    {
        return 27;
    }
    if (mmap(NULL, 0, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) != MAP_FAILED || errno != EINVAL)
    {
        return 28;
    }
    return 0;
}

/** Compare byte keys in three-byte records without reading alignment padding. */
__attribute__((visibility("hidden")))
int compare_keys(const void *left, const void *right)
{
    return *(const unsigned char *)left - *(const unsigned char *)right;
}

/** The qsort_r context selects the key byte within each three-byte record. */
__attribute__((visibility("hidden")))
int compare_column(const void *left, const void *right, void *argument)
{
    size_t column = *(size_t *)argument;
    return ((const unsigned char *)left)[column] - ((const unsigned char *)right)[column];
}

/** A handle searches its own DT_NEEDED tree, and the program handle
 * includes loaded objects plus the process ABI. */
__attribute__((visibility("hidden")))
int check_lookup_scope(void)
{
    Dl_info info;
    if (dladdr((const void *)&check_lookup_scope, &info) == 0 || info.dli_fbase == NULL || info.dli_fname == NULL)
    {
        return 32;
    }
    void *client = dlopen(info.dli_fname, RTLD_NOW);
    if (client == NULL || dlsym(client, "marker") != &marker || dlclose(client) != 0)
    {
        return 33;
    }
    void *runtime = dlopen("libc.so.6", RTLD_NOW);
    void *math = dlopen("libm.so.6", RTLD_NOW);
    if (runtime == NULL || math == NULL || dlsym(runtime, "malloc") != (void *)&malloc ||
        dlsym(math, "pow") != (void *)&pow || dlsym(runtime, "revision") != NULL ||
        dlclose(math) != 0 || dlclose(runtime) != 0)
    {
        return 51;
    }
    void *program = dlopen(NULL, RTLD_NOW);
    if (program == NULL || dlsym(program, "revision") == NULL || dlsym(program, "malloc") == NULL ||
        dlclose(program) != 0)
    {
        return 34;
    }
    return 0;
}

/** The integer arguments span the register save area and the caller's stack. */
__attribute__((visibility("hidden")))
int format_list(char *output, size_t capacity, const char *pattern, ...)
{
    va_list arguments;
    va_start(arguments, pattern);
    int length = vsnprintf(output, capacity, pattern, arguments);
    va_end(arguments);
    return length;
}

/** Mixed widths exercise C variadic promotion and unaligned string offsets. */
__attribute__((visibility("hidden")))
int check_formatting(void)
{
    char text[96];
    const char *expected = "a:b:c:d:e:f:g:h:i:0000002a:-13:V";
    const char *pattern = "%s:%s:%s:%s:%s:%s:%s:%s:%s:%08x:%ld:%c";
    int count = snprintf(text, sizeof(text), pattern, "a", "b", "c", "d", "e", "f", "g", "h", "i", 42u, -13L, 'V');
    if (count != (int)strlen(expected) || strcmp(text, expected) != 0)
    {
        return 35;
    }
    if (format_list(text, 16, pattern, "a", "b", "c", "d", "e", "f", "g", "h", "i", 42u, -13L, 'V') != count ||
        strcmp(text, "a:b:c:d:e:f:g:h") != 0)
    {
        return 36;
    }
    char *allocated = NULL;
    if (asprintf(&allocated, "%s/%02x/%s", "images", 7u, "frame") != 15 ||
        allocated == NULL || strcmp(allocated, "images/07/frame") != 0)
    {
        return 42;
    }
    free(allocated);
    unsigned short components[3] = {0};
    unsigned long long key = 0;
    if (sscanf("12.34.56.abcdef1234", "%hu.%hu.%hu.%llx", components, components + 1, components + 2, &key) != 4 ||
        components[0] != 12 || components[1] != 34 || components[2] != 56 || key != 0xabcdef1234ULL)
    {
        return 37;
    }
    return 0;
}

/** Inline glibc operations share the same locale and FILE layout as calls. */
__attribute__((visibility("hidden")))
int check_public_layouts(void)
{
    const unsigned short *classes = *__ctype_b_loc();
    if ((classes['F'] & (_ISupper | _ISxdigit)) != (_ISupper | _ISxdigit) || classes[EOF] != 0 ||
        (*__ctype_tolower_loc())['Q'] != 'q' || (*__ctype_toupper_loc())['z'] != 'Z')
    {
        return 38;
    }
    if (stdout->_fileno != STDOUT_FILENO || stderr->_fileno != STDERR_FILENO || fileno(stdin) != STDIN_FILENO)
    {
        return 39;
    }
    char *end = NULL;
    errno = 0;
    if (strtoul("  +0xffr", &end, 0) != 255 || *end != 'r' ||
        strtoll("-9223372036854775808", &end, 10) != INT64_MIN || *end != 0 || errno != 0)
    {
        return 40;
    }
    if (strtoull("18446744073709551616z", &end, 10) != UINT64_MAX || *end != 'z' || errno != ERANGE)
    {
        return 41;
    }
    return 0;
}

/** The paired calls save and restore a native C context, including the zero return convention. */
__attribute__((visibility("hidden")))
int check_context(void)
{
    jmp_buf resume;
    switch (setjmp(resume))
    {
    case 0:
        longjmp(resume, 0);
    case 1:
        longjmp(resume, 42);
    case 42:
        return 0;
    default:
        return 43;
    }
}

/** These functions exercise versioned libm references and the driver configuration matcher. */
__attribute__((visibility("hidden")))
int check_driver_interfaces(void)
{
    if (powf(2.0f, -3.0f) != 0.125f || pow(-2.0, 3.0) != -8.0 ||
        log(2.0) < 0.6931471805599 || log(2.0) > 0.6931471805600 ||
        powf(0.25f, 1.5f) != 0.125f || powf(2.0f, -149.0f) != 0x1p-149f)
    {
        return 44;
    }
    regex_t pattern;
    if (regcomp(&pattern, "^render[0-9]+$|coast[.]png$", REG_EXTENDED | REG_NOSUB) != 0)
    {
        return 45;
    }
    int valid = regexec(&pattern, "render123", 0, NULL, 0) == 0 &&
                regexec(&pattern, "/tmp/coast.png", 0, NULL, 0) == 0 &&
                regexec(&pattern, "render", 0, NULL, 0) == REG_NOMATCH &&
                regexec(&pattern, "render1x", 0, NULL, 0) == REG_NOMATCH;
    regfree(&pattern);
    return valid ? 0 : 46;
}

/** Each nonzero return code identifies a failed ABI contract. */
int exercise(unsigned *completed)
{
    unsigned char records[][3] = {{3, 7, 2}, {1, 4, 9}, {2, 5, 8}, {1, 4, 9}, {0, 6, 3}};
    unsigned char sorted[][3] = {{0, 6, 3}, {1, 4, 9}, {1, 4, 9}, {2, 5, 8}, {3, 7, 2}};
    qsort(records, 5, sizeof(records[0]), compare_keys);
    if (memcmp(records, sorted, sizeof(records)) != 0)
    {
        return 29;
    }
    size_t column = 1;
    qsort_r(records, 5, sizeof(records[0]), compare_column, &column);
    if (records[0][1] != 4 || records[4][1] != 7 || records[2][1] != 5)
    {
        return 47;
    }
    int context = check_context();
    if (context != 0)
    {
        return context;
    }
    int interfaces = check_driver_interfaces();
    if (interfaces != 0)
    {
        return interfaces;
    }
    wchar_t wide[] = {0x1234, 0x34, 0x1234, 0};
    if (wcslen(wide) != 3 || wmemchr(wide, 0x34, 1) != NULL || wmemchr(wide, 0x34, 3) != wide + 1)
    {
        return 30;
    }
    char name[16];
    if (strcpy(name, "coast.vert") != name || strchr(name, 0) != name + 10 ||
        strstr(name, "st.") != name + 3 || strstr(name, "") != name || strstr(name, "frag") != NULL)
    {
        return 31;
    }
    int signals = check_signal_mask();
    if (signals != 0)
    {
        return signals;
    }
    int mappings = check_mappings();
    if (mappings != 0)
    {
        return mappings;
    }
    if (starts != 1 || optional_symbol != NULL || pointer != &initial || value != 17 || marker != 23)
    {
        return 10;
    }
    if (previous_revision() != 1 || revision() != 2)
    {
        return 20;
    }
    void *dependency = dlopen("libstate.so", RTLD_NOW);
    if (dependency == NULL || dlsym(dependency, "marker") != &marker)
    {
        return 21;
    }
    int (*selected_revision)(void) = dlsym(dependency, "revision");
    if (selected_revision == NULL || selected_revision() != 2 ||
        dlsym(dependency, "absent") != NULL || dlerror() == NULL || dlerror() != NULL || dlclose(dependency) != 0)
    {
        return 22;
    }
    int scope = check_lookup_scope();
    if (scope != 0)
    {
        return scope;
    }
    int formatting = check_formatting();
    if (formatting != 0)
    {
        return formatting;
    }
    int layouts = check_public_layouts();
    if (layouts != 0)
    {
        return layouts;
    }
    finalized = completed;
    char *bytes = calloc(32, 1);
    if (bytes == NULL || bytes[31] != 0)
    {
        return 11;
    }
    memcpy(bytes, "hello", 5);
    bytes = realloc(bytes, 64);
    if (bytes == NULL || strcmp(bytes, "hello") != 0)
    {
        return 12;
    }
    memmove(bytes + 1, bytes, 6);
    if (memcmp(bytes, "hhello", 7) != 0)
    {
        return 13;
    }
    free(bytes);
    if (pthread_key_create(&key, release_worker_allocation) != 0 || pthread_mutex_lock(&mutex) != 0 ||
        pthread_mutex_lock(&mutex) != 0 || pthread_mutex_unlock(&mutex) != 0)
    {
        return 14;
    }
    const struct timespec expired = {0, 0};
    if (pthread_cond_timedwait(&condition, &mutex, &expired) != ETIMEDOUT)
    {
        return 18;
    }
    if (pthread_rwlock_rdlock(&shared) != 0 || pthread_barrier_init(&barrier, NULL, 2) != 0)
    {
        return 48;
    }
    value = 31;
    marker = 37;
    local_counter = 5;
    errno = EDOM;
    pthread_t thread;
    if (pthread_create(&thread, NULL, check_worker_storage, &marker) != 0)
    {
        return 15;
    }
    cpu_set_t affinity;
    int affinity_status = pthread_getaffinity_np(thread, sizeof(affinity), &affinity);
    while (!ready)
    {
        pthread_cond_wait(&condition, &mutex);
    }
    pthread_mutex_unlock(&mutex);
    int initialized = pthread_once(&once, count_initializations);
    int arrivals[2];
    arrivals[0] = pthread_barrier_wait(&barrier);
    arrivals[1] = pthread_barrier_wait(&barrier);
    void *result = NULL;
    if (pthread_join(thread, &result) != 0 || result != &marker || pthread_key_delete(key) != 0)
    {
        return 16;
    }
    if (initialized != 0 || initializations != 1 || cleanup_order != 213 ||
        pthread_rwlock_unlock(&shared) != 0 || pthread_rwlock_trywrlock(&shared) != 0 ||
        pthread_rwlock_unlock(&shared) != 0 || pthread_rwlock_destroy(&shared) != 0 ||
        pthread_barrier_destroy(&barrier) != 0)
    {
        return 49;
    }
    for (size_t i = 0; i < 2; ++i)
    {
        if (!((arrivals[i] == 0 && worker_arrivals[i] == PTHREAD_BARRIER_SERIAL_THREAD) ||
              (worker_arrivals[i] == 0 && arrivals[i] == PTHREAD_BARRIER_SERIAL_THREAD)))
        {
            return 50;
        }
    }
    if (affinity_status != 0 || CPU_COUNT(&affinity) == 0)
    {
        return 19;
    }
    if (value != 31 || marker != 37 || errno != EDOM || cleanups != 1 || local_counter != 5)
    {
        return 17;
    }
    return 0;
}
