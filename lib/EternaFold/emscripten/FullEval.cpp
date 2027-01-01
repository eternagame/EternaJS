#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <cmath>

#include "FullEval.h"
#include "EmscriptenUtils.h"

#include "../EternaFold/src/Defaults.ipp"
#include "../EternaFold/src/InferenceEngine.hpp"
#include "../EternaFold/src/ParameterManager.ipp"
#include "nnfe_eval.h"

static FullEvalResult* gEvalResult = NULL;

void _eos_cb(int index, int fe) {
    if (gEvalResult != NULL) {
        if (index < 0) {
            int to_insert[] = { index-1, fe }; // shift indices from 1-based to 0-based
            gEvalResult->nodes.insert(gEvalResult->nodes.begin(), to_insert, to_insert + 2);
        } else {
            gEvalResult->nodes.push_back(index - 1); // shift indices from 1-based to 0-based
            gEvalResult->nodes.push_back(fe);
        }
    }
}

extern void (*eos_cb)(int index, int fe);

FullEvalResult* FullEval (int temperature_in, const std::string& seqString, const std::string& structString) {

    double energy;
    FullEvalResult* result = new FullEvalResult();

    gEvalResult = result; // set the collecting array
    eos_cb = _eos_cb; // activate the callback

    energy = eval(seqString, structString, false) / -100.0;

    // clean up
    eos_cb = NULL;
    gEvalResult = NULL;

    result->energy = energy;
    return result;
}



// Prediction copies only a detached, sequence-free model. The temporary
// registration map is released after loading the bundled numeric scores.
static const InferenceEngine<float>& predictionModel() {
    struct Model {
        InferenceEngine<float> engine{false, 0};

        Model() {
            ParameterManager<float> parameters;
            engine.RegisterParameters(parameters);
            std::vector<float> weights;
            parameters.ReadFromFile("EternaFoldParams.v1", weights);
            engine.LoadValues(weights);
            engine.FreezePredictionParameters();
        }
    };
    static const Model model;
    return model.engine;
}

// The editor only reads the structure. FullFoldDefault also returns the
// constrained partition score for callers that request it.
static std::string predictStructure(const std::string& seqString, double* energy) {
    InferenceEngine<float> engine(predictionModel());
    SStruct input;
    input.LoadString(seqString);
    SStruct solution(input);
    if (energy) {
        engine.LoadSequence(input, true);
        engine.ComputeViterbi();
        solution.SetMapping(engine.PredictPairingsViterbi());
    } else {
        // This synchronous WASM module has one fixed, unconstrained prediction model.
        static InferenceEngine<float>::EditHistory history;
        solution.SetMapping(engine.PredictEdited(input, history));
    }
    const auto structure = solution.ConvertMappingToParens(solution.GetMapping()).substr(1);
    if (energy) {
        engine.LoadSequence(solution);
        engine.UseConstraints(solution.GetMapping());
        engine.ComputeInside();
        *energy = 0.0 - engine.ComputeLogPartitionCoefficient();
    }
    return structure;
}

std::string FoldStructure(const std::string& seqString) {
    if (!seqString.empty() && seqString.find_first_not_of('A') == std::string::npos) {
        return std::string(seqString.size(), '.');
    }
    return predictStructure(seqString, nullptr);
}

FullFoldResult* FullFoldDefault(const std::string& seqString, double /* gamma */) {
    double energy;
    const auto structure = predictStructure(seqString, &energy);
    return new FullFoldResult{energy, structure};
}

FullFoldResult* FullFoldTemperature (double temperature_in, const std::string& seqString, double const gamma) {
    return FullFoldDefault(seqString, gamma);
}

DotPlotResult* GetDotPlot (double temperature_in, const std::string& seqString) {

    if (!seqString.empty() && seqString.find_first_not_of('A') == std::string::npos) {
        return new DotPlotResult{0.0, {}};
    }

    InferenceEngine<float> inference_engine(predictionModel());
    SStruct sstruct;
    sstruct.LoadString(seqString);
    inference_engine.LoadSequence(sstruct);

    // MEA
    inference_engine.ComputeDotPlotInside();
    // float logZ_unconstrained = inference_engine.ComputeLogPartitionCoefficient();

    inference_engine.ComputeOutside();
    inference_engine.ComputePosterior();

    const auto& posterior = inference_engine.PosteriorValues();
    
    // ok, now how to index?

    auto autoSeqString = MakeCString(seqString);
    char* string = autoSeqString.get();

    double energy = 0;

    // int seqNum[MAXSEQLENGTH+1];
    int tmpLength = strlen(string) + 1;
    DotPlotResult* result = new DotPlotResult();

    for (int i = 0; i < tmpLength; i++) {
        for (int j = i+1; j < tmpLength; j++) {
            int k = i*(tmpLength+tmpLength-i-1)/2 + j;
            if (!(posterior[k] >= 1e-5)) continue;

            result->plot.push_back(i);
            result->plot.push_back(j);
            result->plot.push_back(posterior[k]);
        }
    }

    result->energy = energy;
    return result;
}

#if false
// binding site data
int g_site_i, g_site_j, g_site_p, g_site_q, g_site_bonus;
int _binding_cb(int i, int j, int* d, int* e) {
    if ((i == g_site_i) && (j == g_site_j)) {
        // fprintf(stderr, "query i:%d j:%d\n", i, j);
        (*d) = g_site_p;
        (*e) = g_site_q;
        return 1;
    }
    return 0;
}

DBL_TYPE _binding_site_cb(int i, int j, int p, int q) {
    // fprintf(stderr, "cb i:%d j:%d p:%d q:%d\n", i, j, p, q);
    if ((i == g_site_i) && (j == g_site_j) && (p == g_site_p) && (q == g_site_q)) {
        // fprintf(stderr, "cb match\n");
        return g_site_bonus * -.01;
    }

    return 0.;
}

extern int (*binding_cb)(int i, int j, int* d, int* e);
extern DBL_TYPE (*binding_site_cb)(int i, int j, int p, int q);

FullFoldResult* FullFoldWithBindingSite (const std::string& seqString, int site_i, int site_p, int site_j, int site_q, int site_bonus) {
    auto autoSeqString = MakeCString(seqString);
    char* string = autoSeqString.get();

    int seqNum[MAXSEQLENGTH+1];
    int tmpLength;
    dnaStructures mfeStructs = {NULL, 0, 0, 0, 0};
    int j;

    tmpLength = strlen(string);
    convertSeq(string, seqNum, tmpLength);

    // activate binding site callbacks
    binding_cb = _binding_cb;
    binding_site_cb = _binding_site_cb;
    g_site_i = site_i;
    g_site_p = site_p;
    g_site_j = site_j;
    g_site_q = site_q;
    g_site_bonus = site_bonus;
    mfeFullWithSym(seqNum, tmpLength, &mfeStructs, 3, RNA,
                   1 /*DANGLETYPE*/, 37, TRUE, 1, SODIUM_CONC, MAGNESIUM_CONC,
                   USE_LONG_HELIX_FOR_SALT_CORRECTION);
    // clean up
    binding_site_cb = NULL;
    binding_cb = NULL;

    FullFoldResult* result = new FullFoldResult();

    for (j = 0; j < mfeStructs.seqlength; j++) {
        if (mfeStructs.validStructs[0].theStruct[j] > j) {
            result->structure.push_back('(');
        } else if( mfeStructs.validStructs[0].theStruct[j] == -1) {
            result->structure.push_back('.');
        } else {
            result->structure.push_back(')');
        }
    }

    result->mfe = mfeStructs.validStructs[0].correctedEnergy;
    clearDnaStructures(&mfeStructs);

    return result;
}

FullFoldResult* CoFoldSequence (const std::string& seqString) {
    auto autoSeqString = MakeCString(seqString);
    char* string = autoSeqString.get();

    int seqNum[MAXSEQLENGTH+1];
    dnaStructures mfeStructs = {NULL, 0, 0, 0, 0};
    int i, j;
    char* pc;

    do {
        pc = strchr(string, '&');
        if (pc) (*pc) = '+';
    } while(pc);

    int seqLength = strlen(string);
    convertSeq(string, seqNum, seqLength);

    mfeFullWithSym(seqNum, seqLength, &mfeStructs, 3, RNA,
                   1 /*DANGLETYPE*/, 37, TRUE, 1, SODIUM_CONC, MAGNESIUM_CONC,
                   USE_LONG_HELIX_FOR_SALT_CORRECTION);

    std::string outStructure;
    for (j = 0; j < mfeStructs.seqlength; j++) {
        if (mfeStructs.validStructs[0].theStruct[j] > j) {
            outStructure.push_back('(');
        } else if( mfeStructs.validStructs[0].theStruct[j] == -1) {
            outStructure.push_back('.');
        } else {
            outStructure.push_back(')');
        }
    }

    std::string constraints = outStructure;
    for (pc = string, i = 0, j = 0; (*pc); pc++, j++) {
        auto value = ((*pc) == '+' ? '&' : constraints[i++]);
        if (j < outStructure.length()) {
            outStructure[j] = value;
        } else {
            outStructure.push_back(value);
        }
    }

    FullFoldResult* result = new FullFoldResult();
    result->mfe = mfeStructs.validStructs[0].correctedEnergy;
    result->structure = outStructure;

    clearDnaStructures(&mfeStructs);

    return result;
}

FullFoldResult* CoFoldSequenceWithBindingSite (const std::string& seqString, int site_i, int site_p, int site_j, int site_q, int site_bonus) {
    auto autoSeqString = MakeCString(seqString);
    char* string = autoSeqString.get();

    int seqNum[MAXSEQLENGTH+1];
    dnaStructures mfeStructs = {NULL, 0, 0, 0, 0};
    int i, j;

    char* pc;
    do {
        pc = strchr(string, '&');
        if (pc) (*pc) = '+';
    } while(pc);

    int seqLength = strlen(string);
    convertSeq(string, seqNum, seqLength);

    // activate binding site callbacks
    binding_cb = _binding_cb;
    binding_site_cb = _binding_site_cb;
    g_site_i = site_i;
    g_site_p = site_p;
    g_site_j = site_j;
    g_site_q = site_q;
    g_site_bonus = site_bonus;
    mfeFullWithSym(seqNum, seqLength, &mfeStructs, 3, RNA,
                   1 /*DANGLETYPE*/, 37, TRUE, 1, SODIUM_CONC, MAGNESIUM_CONC,
                   USE_LONG_HELIX_FOR_SALT_CORRECTION);
    // clean up
    binding_site_cb = NULL;
    binding_cb = NULL;

    std::string outStructure;
    for (j = 0; j < mfeStructs.seqlength; j++) {
        if (mfeStructs.validStructs[0].theStruct[j] > j) {
            outStructure.push_back('(');
        } else if( mfeStructs.validStructs[0].theStruct[j] == -1) {
            outStructure.push_back('.');
        } else {
            outStructure.push_back(')');
        }
    }

    std::string constraints = outStructure;
    for (pc = string, i = 0, j = 0; (*pc); pc++, j++) {
        auto value = ((*pc) == '+' ? '&' : constraints[i++]);
        if (j < outStructure.length()) {
            outStructure[j] = value;
        } else {
            outStructure.push_back(value);
        }
    }

    FullFoldResult* result = new FullFoldResult();
    result->mfe = mfeStructs.validStructs[0].correctedEnergy;
    result->structure = outStructure;

    clearDnaStructures(&mfeStructs);

    return result;
}

#endif
