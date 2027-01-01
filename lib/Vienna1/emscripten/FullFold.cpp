#include "FullFold.h"
#include "EmscriptenUtils.h"

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <cmath>

extern "C" {
    #include "fold.h"
    #include "cofold.h"
    #include "part_func.h"
    #include "utils.h"
    #include "fold_vars.h"
    #include "PS_dot.h"
}

extern int estimate_mode;

static void Die (const char* message) {
    fprintf(stderr, message);
    exit(1);
}

static struct plist* make_plist (int length, double pmin) {
    /* convert matrix of pair probs to plist */
    struct plist *pl;
    int i, j, k = 0, maxl;
    maxl = 2 * length;
    pl = (struct plist *) space(maxl * sizeof(struct plist));
    k = 0;
    for (i = 1; i < length; i++)
        for (j = i + 1; j <= length; j++) {
            if (pr[iindx[i] - j] < pmin) continue;
            if (k >= maxl - 1) {
                maxl *= 2;
                pl = (struct plist *) xrealloc(pl, maxl * sizeof(struct plist));
            }
            pl[k].i = i;
            pl[k].j = j;
            pl[k++].p = pr[iindx[i] - j];
        }
    pl[k].i = 0;
    pl[k].j = 0;
    pl[k++].p = 0;
    return pl;
}

static struct plist* b2plist (const char *struc) {
    /* convert bracket string to plist */
    short *pt;
    struct plist *pl;
    int i, k = 0;
    pt = make_pair_table(struc);
    pl = (struct plist *) space(strlen(struc) / 2 * sizeof(struct plist));
    for (i = 1; i < strlen(struc); i++) {
        if (pt[i] > i) {
            pl[k].i = i;
            pl[k].j = pt[i];
            pl[k++].p = 0.95 * 0.95;
        }
    }
    free(pt);
    pl[k].i = 0;
    pl[k].j = 0;
    pl[k++].p = 0.;
    return pl;
}

static char* InitConstraints (const char* string, const char* structure) {
    char* constraints = (char *) space(sizeof(char)*(strlen(string) + 1));

    // convention for the structure variable:
    // - empty => no constraints, normal fold
    // - same length as sequence => the Vienna-style constraint .|<>()
    // - twice the length of the sequence => estimate mode, pairs of (U|P) combined with [-9,+9]
    //
    if(strlen(structure) == 0) {
        fold_constrained = 0;
        estimate_mode = 0;

    } else {
        if(strlen(structure) != strlen(string) * 2) {
            estimate_mode = 0;
            if(strlen(structure) != strlen(string)) {
                fprintf(stderr,"ViennaRNA : Wrong constraint length %d %d\n", strlen(structure), strlen(string));
                fold_constrained = 0;
            } else {
                strcpy(constraints, structure);
                fold_constrained = 1;
            }
        } else {
            int ii;
            fold_constrained = 1;
            estimate_mode = 1;

            for(ii=0; ii<strlen(string); ii++) {

                char multiplier = 1;
                int num = structure[2*ii+1] - '0';
                char level = 0;

                if(num < 0 || num > 9) {
                    fold_constrained = 0;
                    fprintf(stderr,"ViennaRNA : Wrong constraint weight\n");
                    break;
                }

                level = (char)(num);

                if(structure[2*ii] == 'P') {
                    multiplier = -1;
                } else if(structure[2*ii] == 'U') {
                    multiplier = 1;
                } else {
                    fprintf(stderr,"ViennaRNA : unrecognized constraint\n");
                    fold_constrained = 0;
                    break;
                }

                constraints[ii] = level * multiplier;
            }
        }
    }

    return constraints;
}


FullFoldResult* FullFoldDefault (const std::string& seqString, const std::string& structString) {
    forget_game_fold();
    auto autoSeqString = MakeCString(seqString);
    auto autoStructure = MakeCString(structString);

    char* string = autoSeqString.get();
    char* structure = autoStructure.get();

    char* constraints = InitConstraints(string, structure);

    double energy = fold(string, constraints);

    FullFoldResult* result = new FullFoldResult();
    result->mfe = energy;
    result->structure = constraints;

    free_arrays();
    free(constraints);

    return result;
}

// A canonical single strand with none of AU, GU or GC cannot form a pair.
static bool HasNoCanonicalPairs(const std::string& sequence) {
    enum : unsigned { A = 1u, C = 2u, G = 4u, U = 8u };
    unsigned seen = 0;
    for (char base : sequence) {
        switch (base) {
            case 'A': if (seen & U) return false; seen |= A; break;
            case 'C': if (seen & G) return false; seen |= C; break;
            case 'G': if (seen & (C | U)) return false; seen |= G; break;
            case 'U': if (seen & (A | G)) return false; seen |= U; break;
            default: return false;
        }
    }
    return true;
}

FullFoldResult* FullFoldTemperature (double temperature_in, const std::string& seqString, const std::string& structString) {
    auto autoSeqString = MakeCString(seqString);
    auto autoStructure = MakeCString(structString);

    char* string = autoSeqString.get();
    char* structure = autoStructure.get();

    char* constraints = InitConstraints(string, structure);

    temperature = temperature_in;

    // Skip the DP only when no base pair is possible under this model.
    if (structString.empty() && !seqString.empty() && backtrack_type == 'F'
        && energy_set == 0 && nonstandards == nullptr
        && HasNoCanonicalPairs(seqString)) {
        // Keep the temperature-dependent parameters and pairing table in sync.
        forget_game_fold();
        update_fold_params();
        free(constraints);
        return new FullFoldResult{0.0, std::string(seqString.size(), '.')};
    }

    double energy;
    if (structString.empty() && seqString.size() == strlen(string)) {
        energy = fold_game_edit(string, constraints);
    } else {
        forget_game_fold();
        energy = fold(string, constraints);
    }

    FullFoldResult* result = new FullFoldResult();
    result->mfe = energy;
    result->structure = constraints;

    free_arrays();
    free(constraints);

    return result;
}

DotPlotResult* GetDotPlot (double temperature_in, const std::string& seqString, const std::string& dotplotStructString) {
    forget_game_fold();
    auto autoSeqString = MakeCString(seqString);
    auto autoDotPlotString = MakeCString(dotplotStructString);
    char* string = autoSeqString.get();
    char* dotplot_structure = autoDotPlotString.get();

    const char* structure = "";

    char* constraints = InitConstraints(string, structure);

    int    length;
    double energy;
    double min_en = 0;
    double kT, sfact=1.07;
    double tmp;
    char *probabilities;
    char *probIndex;

    plist *pl,*mf,*pl1;

    length = (int) strlen(string);

    temperature = temperature_in;
    probabilities = (char *) calloc(sizeof(char), length * length * 30);
    probIndex = probabilities;

    kT = (temperature+273.15)*1.98717/1000.; /* in Kcal */
    pf_scale = exp(-(sfact*min_en)/kT/length); // This probably isn't being used?

    init_pf_fold(length);
    energy = pf_fold(string,constraints);

    pl = make_plist(length, 1e-5);
    mf = b2plist(dotplot_structure);

    //fprintf(stderr, "case 1-2 %d", sizeof(char) * length * length * 30);

    /* print boxes in upper right half*/
    //int pcount = 0;
    for (pl1=pl; pl1->i>0; pl1++) {
        tmp = sqrt(pl1->p);
        //pcount++;
        probIndex += sprintf(probIndex, "%d %d %1.9f ubox ", pl1->i, pl1->j, tmp);
    }

    /* print boxes in lower left half (mfe) */
    for (pl1=mf; pl1->i>0; pl1++) {
        tmp = sqrt(pl1->p);
        //pcount++;
        probIndex += sprintf(probIndex, "%d %d %1.7f lbox ", pl1->i, pl1->j, tmp);
    }

    DotPlotResult* result = new DotPlotResult();
    result->energy = energy;
    result->probabilitiesString = probabilities;

    free_pf_arrays();
    free(constraints);
    free(pl);
    free(mf);
    free(probabilities);

    return result;
}

FullFoldResult* FullFoldWithBindingSite (const std::string& seqString, const std::string& structString, int switch_bp_i, int switch_bp_p, int switch_bp_j, int switch_bp_q, int switch_bp_bonus) {
    forget_game_fold();
    auto autoSeqString = MakeCString(seqString);
    auto autoStructure = MakeCString(structString);

    char* string = autoSeqString.get();
    char* structure = autoStructure.get();

    char* constraints = InitConstraints(string, structure);

    double energy = fold_with_binding_site(string, constraints,switch_bp_i, switch_bp_p, switch_bp_j, switch_bp_q, switch_bp_bonus);

    FullFoldResult* result = new FullFoldResult();
    result->mfe = energy;
    result->structure = constraints;

    free_arrays();
    free(constraints);

    return result;
}

FullFoldResult* CoFoldSequence (const std::string& seqString, const std::string& structString) {
    forget_game_fold();
    auto autoSeqString = MakeCString(seqString);
    auto autoStructure = MakeCString(structString);

    char* string = autoSeqString.get();
    char* structure = autoStructure.get();

    char* constraints = InitConstraints(string, structure);

    char* cut = strchr(string, '&');
    if (cut) {
        *cut = '\0';
        strcat(string, cut+1);
        cut_point = cut - string;
        if (constraints[0]) {
            constraints[cut_point] = '\0';
            strcat(constraints, constraints+cut_point+1);
        }
        cut_point++;
    } else {
        fprintf(stderr, "missing cut point\n");

        FullFoldResult* result = new FullFoldResult();
        result->mfe = 0;
        result->structure = "";
        return result;
    }

    double energy = cofold(string, constraints);
    cut_point--; // back to 0-based

    FullFoldResult* result = new FullFoldResult();
    result->mfe = energy;

    result->structure = constraints;
    result->structure.insert(cut_point, "&");

    // clean-up
    cut_point = -1;
    free_co_arrays(); // IMPORTANT, NOT free_arrays()
    free(constraints);

    return result;
}

FullFoldResult* CoFoldSequenceWithBindingSite (const std::string& seqString, const std::string& structString, int switch_bp_i, int switch_bp_p, int switch_bp_j, int switch_bp_q, int switch_bp_bonus) {
    forget_game_fold();
    auto autoSeqString = MakeCString(seqString);
    auto autoStructure = MakeCString(structString);

    char* string = autoSeqString.get();
    char* structure = autoStructure.get();

    char* constraints = InitConstraints(string, structure);

    char* cut = strchr(string, '&');
    if (cut) {
        *cut = '\0';
        strcat(string, cut+1);
        cut_point = cut - string;
        if (constraints[0]) {
            constraints[cut_point] = '\0';
            strcat(constraints, constraints+cut_point+1);
        }
        cut_point++;
    } else {
        fprintf(stderr, "missing cut point\n");
        FullFoldResult* result = new FullFoldResult();
        result->mfe = 0;
        result->structure = "";
        return result;
    }

    double energy = cofold_with_binding_site(string, constraints,switch_bp_i,  switch_bp_p, switch_bp_j, switch_bp_q, switch_bp_bonus);
    cut_point--; // back to 0-based

    FullFoldResult* result = new FullFoldResult();
    result->structure = constraints;
    result->structure.insert(cut_point, "&");
    result->mfe = energy;

    // clean-up
    cut_point = -1;
    free_co_arrays(); // IMPORTANT, NOT free_arrays()
    free(constraints);

    return result;
}
