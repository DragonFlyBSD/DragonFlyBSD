/*
 * tfe: a scripted test frontend for the installer's backend.
 * See tfe.h.
 */

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libdfui/dfui.h"

#include "tfe.h"

/*
 * Set the "id=value;id=value" pairs in a row, adding missing cells.
 */
static void
set_fields(struct dfui_dataset *ds, const char *fields)
{
	char *copy, *p, *pair, *value;
	struct dfui_celldata *cd;

	if (fields == NULL)
		return;
	copy = p = strdup(fields);
	while ((pair = strsep(&p, ";")) != NULL) {
		if ((value = strchr(pair, '=')) == NULL)
			continue;
		*value++ = '\0';
		if ((cd = dfui_dataset_celldata_find(ds, pair)) != NULL)
			dfui_celldata_set_value(cd, value);
		else
			dfui_dataset_celldata_add(ds, pair, value);
	}
	free(copy);
}

static void
trace_unexpected(FILE *trace, const struct dfui_form *f, const char *want)
{
	struct dfui_action *ac;
	FILE *out[2] = { trace, stderr };
	const char *desc;
	int i;

	desc = dfui_info_get_short_desc(dfui_form_get_info(f));
	for (i = 0; i < 2; i++) {
		if (out[i] == NULL)
			continue;
		fprintf(out[i], "unexpected form %s (script: %s); actions:",
		    dfui_form_get_id(f), want != NULL ? want : "end");
		for (ac = dfui_form_action_get_first(f); ac != NULL;
		    ac = dfui_action_get_next(ac))
			fprintf(out[i], " %s", dfui_action_get_id(ac));
		fprintf(out[i], "\n  \"%.200s\"\n", desc != NULL ? desc : "");
	}
}

/*
 * The answer to a form: its own rows, the first one changed by the
 * step's fields; a form with fields but no rows gets one row.
 */
static struct dfui_response *
answer(const struct dfui_form *f, const struct tfe_step *st)
{
	struct dfui_response *r;
	struct dfui_dataset *ds, *nds;
	struct dfui_field *fi;
	int first = 1;

	r = dfui_response_new(dfui_form_get_id(f), st->action);
	for (ds = dfui_form_dataset_get_first(f); ds != NULL;
	    ds = dfui_dataset_get_next(ds)) {
		nds = dfui_dataset_dup(ds);
		if (first)
			set_fields(nds, st->fields);
		first = 0;
		dfui_response_dataset_add(r, nds);
	}
	if (first && dfui_form_field_get_first(f) != NULL) {
		nds = dfui_dataset_new();
		for (fi = dfui_form_field_get_first(f); fi != NULL;
		    fi = dfui_field_get_next(fi))
			dfui_dataset_celldata_add(nds, dfui_field_get_id(fi), "");
		set_fields(nds, st->fields);
		dfui_response_dataset_add(r, nds);
	}
	return (r);
}

int
tfe_run(const char *rendezvous, const struct tfe_step *steps, int nsteps,
    FILE *trace)
{
	struct dfui_connection *c;
	struct dfui_response *r;
	struct dfui_form *f;
	struct dfui_progress *pr;
	void *payload;
	char msgtype;
	int used = 0, done = 0, error = 0;

	/*
	 * A backend that dies between two messages leaves the next request
	 * without a reader.  Let that write fail, so the test reports the
	 * crash, instead of being killed by SIGPIPE.
	 */
	signal(SIGPIPE, SIG_IGN);

	c = dfui_connection_new(DFUI_TRANSPORT_NPIPE, rendezvous);
	if (c == NULL || dfui_fe_connect(c) != DFUI_SUCCESS) {
		fprintf(stderr, "tfe: cannot connect on %s\n", rendezvous);
		return (-1);
	}

	while (!done && !error) {
		if (dfui_fe_receive(c, &msgtype, &payload) != DFUI_SUCCESS) {
			fprintf(stderr, "tfe: receive failed\n");
			error = 1;
			break;
		}
		switch (msgtype) {
		case DFUI_BE_MSG_PRESENT:
			f = payload;
			if (used >= nsteps ||
			    strcmp(dfui_form_get_id(f),
			    steps[used].form) != 0) {
				trace_unexpected(trace, f,
				    used < nsteps ? steps[used].form : NULL);
				dfui_form_free(f);
				dfui_fe_abort(c);
				error = 1;
				break;
			}
			if (steps[used].action == NULL) {
				if (trace != NULL)
					fprintf(trace, "form %s -> abort\n",
					    dfui_form_get_id(f));
				used++;
				dfui_form_free(f);
				dfui_fe_abort(c);
				done = 1;
				break;
			}
			if (trace != NULL)
				fprintf(trace, "form %s -> %s\n",
				    dfui_form_get_id(f), steps[used].action);
			r = answer(f, &steps[used]);
			used++;
			dfui_fe_submit(c, r);
			dfui_response_free(r);
			dfui_form_free(f);
			break;
		case DFUI_BE_MSG_PROG_BEGIN:
			pr = payload;
			if (trace != NULL)
				fprintf(trace, "progress %s\n", dfui_info_get_name(
				    dfui_progress_get_info(pr)));
			dfui_progress_free(pr);
			dfui_fe_progress_continue(c);
			break;
		case DFUI_BE_MSG_PROG_UPDATE:
			dfui_progress_free(payload);
			dfui_fe_progress_continue(c);
			break;
		case DFUI_BE_MSG_PROG_END:
			dfui_fe_progress_continue(c);
			break;
		case DFUI_BE_MSG_SET_GLOBAL:
			dfui_property_free(payload);
			dfui_fe_confirm_set_global(c);
			break;
		case DFUI_BE_MSG_STOP:
			dfui_fe_confirm_stop(c);
			done = 1;
			break;
		default:
			fprintf(stderr, "tfe: unknown message '%c'\n", msgtype);
			error = 1;
			break;
		}
	}
	if (trace != NULL)
		fflush(trace);
	dfui_fe_disconnect(c);
	dfui_connection_free(c);
	return (error ? -1 : used);
}
