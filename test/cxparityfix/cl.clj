(ns cxparity.cl)

(defn sw [x]
  (case x
    1 10
    2 20
    3 30
    0))

(defn swc [x]
  (cond
    (= x 1) 10
    (= x 2) 20
    (= x 3) 30
    :else 0))

(defn bo [a b c]
  (if (or (and a b) c) 1 0))

(defn te [a]
  (if a 1 2))

(defn nl [xs ys]
  (doseq [i xs]
    (doseq [j ys]
      (when (= i j)
        (println i)))))

(defn tc [f g]
  (try
    (f)
    (catch Exception e (g e))))

(defn t2 [f g]
  (try
    (f)
    (catch IllegalStateException e (g e))
    (catch Exception e (g e))))

(defn swt [x]
  (cond
    (= x 1) 10
    (= x 2) 20
    (= x 3) 30
    true 0))

(defn swd [x a b c]
  (cond-> x
    a inc
    b dec
    c str))

(defn teq [a]
  (clojure.core/when a 1))

(defn tef [xs]
  (when-first [x xs] x))

(defn co [xs a]
  (for [y xs :when (> y a)] y))

(defn oc [a]
  (some-> a :b :c))
