#include "dtw.h"

float dtw(const std::vector<float> &seq1, const std::vector<float> &seq2)
{
  std::vector<std::vector<float>> score(seq1.size());

  for (int i = 0; i < seq1.size(); i++)
  {
    score[i].resize(seq2.size());
  }

  for (int i = 0; i < seq1.size(); i++)
  {
    for (int j = 0; j < seq2.size(); j++)
    {
      score[i][j] = fabs(seq1[i] - seq2[j]);
    }
  }

  for (int i = 1; i < seq1.size(); i++)
  {
    score[i][0] += score[i - 1][0];
  }

  for (int j = 1; j < seq2.size(); j++)
  {
    score[0][j] += score[0][j - 1];
  }

  for (int i = 1; i < seq1.size(); i++)
  {
    for (int j = 1; j < seq2.size(); j++)
    {
      score[i][j] += std::min(std::min(score[i - 1][j], score[i][j - 1]),
                              score[i - 1][j - 1]);
    }
  }

  float diff = score[seq1.size() - 1][seq2.size() - 1];

  return diff;
}

float norm_dtw(const std::vector<float> &seq1, const std::vector<float> &seq2)
{
  int n = seq1.size();
  int m = seq2.size();
  std::vector<std::vector<float>> score(n, std::vector<float>(m));

  // Step 1: Fill cost matrix (local cost)
  for (int i = 0; i < n; i++)
    for (int j = 0; j < m; j++)
      score[i][j] = fabs(seq1[i] - seq2[j]);

  // Step 2: Initialize borders
  for (int i = 1; i < n; i++)
    score[i][0] += score[i - 1][0];
  for (int j = 1; j < m; j++)
    score[0][j] += score[0][j - 1];

  // Step 3: Fill DTW matrix
  for (int i = 1; i < n; i++)
  {
    for (int j = 1; j < m; j++)
    {
      score[i][j] += std::min(std::min(score[i - 1][j], score[i][j - 1]),
                              score[i - 1][j - 1]);
    }
  }

  // Step 4: Backtrack to get path length
  int i = n - 1, j = m - 1;
  int path_len = 1;
  while (i > 0 || j > 0)
  {
    if (i > 0 && j > 0)
    {
      float diag = score[i - 1][j - 1];
      float up = score[i - 1][j];
      float left = score[i][j - 1];

      if (diag <= up && diag <= left)
      {
        i--;
        j--;
      }
      else if (up < left)
      {
        i--;
      }
      else
      {
        j--;
      }
    }
    else if (i > 0)
    {
      i--;
    }
    else
    {
      j--;
    }
    path_len++;
  }

  float dtw_cost = score[n - 1][m - 1];
  return dtw_cost / path_len; // Normalized DTW
}

void para_cal_dtw_dm(const std::vector<std::vector<float>> &siga,
                     const std::vector<std::vector<float>> &sigb,
                     const int &t_num,
                     std::vector<std::vector<float>> &dist_matrix)
{

  int siga_n = siga.size();
  int sigb_n = sigb.size();
  dist_matrix.resize(siga_n, std::vector<float>(sigb_n));

  omp_set_num_threads(t_num);
#pragma omp parallel for collapse(2) schedule(dynamic)
  for (int i = 0; i < siga_n; i++)
  {
    for (int j = 0; j < sigb_n; j++)
    {
      dist_matrix[i][j] = dtw(siga[i], sigb[j]);
    }
  }
}

/**
 * Performs prefix DTW to find the optimal endpoint in a reference signal
 * that best matches a given query signal (fixed start, open end).
 *
 * @param query The short signal to be fully matched.
 * @param ref The long signal where we search for the best endpoint.
 * @return int containing best_end_index.
 */
int prefix_dtw(const std::vector<float> &query, const std::vector<float> &ref)
{
  int query_len = query.size();
  int ref_len = ref.size();

  // Handle edge cases
  if (query_len == 0 || ref_len == 0)
  {
    return -1;
  }

  // Use two 1D arrays to optimize space complexity to O(ref_len)
  std::vector<float> prev_row(ref_len, 0.0);
  std::vector<float> curr_row(ref_len, 0.0);

  // Initialize the first row (matching query[0] with ref[0...j])
  curr_row[0] = std::abs(query[0] - ref[0]);
  for (int j = 1; j < ref_len; ++j)
  {
    curr_row[j] = curr_row[j - 1] + std::abs(query[0] - ref[j]);
  }

  // DP state transitions
  for (int i = 1; i < query_len; ++i)
  {
    // Shift current row to previous row
    prev_row = curr_row;

    // Initialize the first column of the current row (matching query[0...i] with ref[0])
    curr_row[0] = prev_row[0] + std::abs(query[i] - ref[0]);

    // Fill the rest of the current row
    for (int j = 1; j < ref_len; ++j)
    {
      double cost = std::abs(query[i] - ref[j]);

      double min_prev_cost = std::min({
          curr_row[j - 1], // Insertion (left)
          prev_row[j],     // Deletion (top)
          prev_row[j - 1]  // Match (top-left)
      });

      curr_row[j] = cost + min_prev_cost;
    }
  }

  // Find the minimum distance in the last row to get the best endpoint in ref
  double min_dist = std::numeric_limits<double>::infinity();
  int best_idx = -1;

  for (int j = 0; j < ref_len; ++j)
  {
    if (curr_row[j] < min_dist)
    {
      min_dist = curr_row[j];
      best_idx = j;
    }
  }

  return best_idx;
}