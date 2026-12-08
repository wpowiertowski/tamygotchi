/*
 * Host test for tamy_activity.c (apps/muse/patches/0003), on event sequences
 * like the ones the M2 probe recorded. `tools/lab muse activity-test` runs it;
 * by hand, against the patched SDK:
 *   cc -std=c11 -Wall -Wextra -Werror -I <sdk>/esp32/components/muse \
 *      apps/muse/tests/activity_test.c <sdk>/esp32/components/muse/tamy_activity.c
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tamy_activity.h"

static int s_fails;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            s_fails++;                                                    \
        }                                                                 \
    } while (0)

static tamy_activity_t get(void)
{
    tamy_activity_t v;
    CHECK(tamy_activity_get(&v));
    return v;
}

#define S 1000000LL   /* microseconds per second */

int main(void)
{
    const char *root = "agent-root", *other = "agent-other";
    int64_t t = 10 * S;

    /* The snapshot on subscribe: online, nothing known before. */
    tamy_activity_status(root, "online", "online", false, t);
    tamy_activity_t v = get();
    CHECK(!v.busy && v.done == 0 && v.label[0] == '\0');

    /* Work starts with a generic label: busy, no words yet. */
    tamy_activity_status(root, "working", "is working", false, t += S);
    v = get();
    CHECK(v.busy && v.since_us == t && v.label[0] == '\0');
    int64_t since = t;

    /* A specific label shows; a later generic one keeps it. */
    tamy_activity_status(root, "working", "Researching comparison", false, t += S);
    CHECK(!strcmp(get().label, "Researching comparison"));
    tamy_activity_status(root, "responding", "is responding", false, t += S);
    v = get();
    CHECK(!strcmp(v.label, "Researching comparison") && v.since_us == since);
    tamy_activity_status(root, "waiting_for_subagents", "Checking retailers", false, t += S);
    CHECK(!strcmp(get().label, "Checking retailers"));

    /* Done: one count, at that time, words cleared. */
    tamy_activity_status(root, "online", "online", false, t += S);
    v = get();
    CHECK(!v.busy && v.done == 1 && v.done_us == t && v.label[0] == '\0');

    /* An idle status from an agent never seen busy changes nothing. */
    tamy_activity_status(other, "online", "online", false, t += S);
    CHECK(get().done == 1);

    /* The gadget's own request finishing isn't celebrated here. */
    tamy_activity_status(root, "working", "is working", true, t += S);
    tamy_activity_status(root, "online", "online", true, t += S);
    v = get();
    CHECK(!v.busy && v.done == 1);

    /* Two agents: busy until both are done, done once. */
    tamy_activity_status(root, "working", "Building artifact", false, t += S);
    tamy_activity_status(other, "working", "Searching images", false, t += S);
    tamy_activity_status(root, "online", "online", false, t += S);
    v = get();
    CHECK(v.busy && v.done == 1);
    tamy_activity_status(other, "online", "online", false, t += S);
    v = get();
    CHECK(!v.busy && v.done == 2);

    /* Gone quiet for 15 minutes isn't done. */
    tamy_activity_status(root, "working", "Checking fees", false, t += S);
    tamy_activity_expire(t + 14 * 60 * S);
    CHECK(get().busy);
    tamy_activity_expire(t + 16 * 60 * S);
    v = get();
    CHECK(!v.busy && v.done == 2);

    /* Losing the subscription isn't done either. */
    t += 20 * 60 * S;
    tamy_activity_status(root, "working", "Recording notes", false, t);
    CHECK(get().busy);
    tamy_activity_reset();
    v = get();
    CHECK(!v.busy && v.done == 2);
    CHECK(!tamy_activity_busy());

    /* A long label is cut on a UTF-8 character boundary. */
    char longest[96];
    memset(longest, 'a', TAMY_ACTIVITY_LABEL_MAX - 2);
    strcpy(longest + TAMY_ACTIVITY_LABEL_MAX - 2, "\xc3\xa9 and more");   /* é straddles the limit */
    tamy_activity_status(root, "working", longest, false, t += S);
    v = get();
    CHECK(strlen(v.label) == TAMY_ACTIVITY_LABEL_MAX - 2);   /* the é is dropped whole */

    /* No agent id and no code are tolerated. */
    tamy_activity_status(NULL, "working", "Untitled", false, t += S);
    tamy_activity_status(root, NULL, NULL, false, t += S);
    CHECK(get().busy);

    if (s_fails) {
        fprintf(stderr, "%d check(s) failed\n", s_fails);
        return 1;
    }
    puts("activity_test: ok");
    return 0;
}
